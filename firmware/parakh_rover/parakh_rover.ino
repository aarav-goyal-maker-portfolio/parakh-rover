/*************************************************
 * Parakh Rover — main firmware (ESP32 DevKit V1)
 *
 *  - WiFi: joins STA_SSID, or makes its own "Parakh-Rover" hotspot
 *  - Web UI + WebSocket control at http://192.168.4.1 (phone or laptop)
 *  - 6-wheel skid steer on 2x L298N with soft start, speed cap, deadman stop
 *  - Soil probe rack & pinion (2x SG90) with automatic sample sequence
 *  - Sensors: HD-38 soil moisture, MQ-135, BMP280, MPU-6500, HC-SR04, battery
 *  - The ESP32 camera registers itself here so the UI can show its stream
 *  - Wireless uploads (ArduinoOTA) so the lid doesn't have to come off
 *
 * Libraries (Library Manager): "ESP Async WebServer" + "Async TCP" (both by
 * ESP32Async), "Adafruit BMP280 Library". Board: "ESP32 Dev Module".
 * Edit config.h for WiFi and pins.
 *************************************************/
#include <WiFi.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <esp_system.h>
#include <stdarg.h>

#include "config.h"
#include "settings.h"
#include "drive.h"
#include "probe.h"
#include "sensors.h"
#include "web_ui.h"

#if ESP_ARDUINO_VERSION_MAJOR < 3
#error "Needs Arduino-ESP32 core 3.x (Boards Manager > esp32 by Espressif)"
#endif

Settings cfg;
Drive drive;
Probe probe;
Sensors sensors;
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

// Commands from the web server task are queued and run in loop(), so all
// hardware access happens on one task.
struct Cmd { char text[64]; };
QueueHandle_t cmdQueue;

// State shared with the web server task (guarded by stateLock).
SemaphoreHandle_t stateLock;
char statusJson[1700] = "{}";
char camIp[40] = "";
uint32_t camSeenMs = 0;

struct Sample {
  uint32_t id, upS;
  uint16_t raw;
  float pct, tempC, ppm;
};
constexpr uint8_t MAX_SAMPLES = 40;
Sample samples[MAX_SAMPLES];
uint8_t nSamples = 0;
uint32_t sampleId = 0;

struct { uint32_t id = 0; uint32_t ms = 0; char text[96] = ""; } lastMsg;
const char *resetReason = "unknown";
uint32_t brownouts = 0;
bool otaActive = false;
bool staMode = false;

// ———————————————— helpers ————————————————
void event(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(lastMsg.text, sizeof(lastMsg.text), fmt, ap);
  va_end(ap);
  lastMsg.id++;
  lastMsg.ms = millis();
  Serial.printf("[event] %s\n", lastMsg.text);
}

// Tiny JSON writer: keeps track of commas so the telemetry builder stays readable.
struct JsonOut {
  char *buf; size_t cap; size_t len = 0; bool first = true;
  JsonOut(char *b, size_t c) : buf(b), cap(c) { buf[0] = 0; }
  void put(const char *fmt, ...) {
    if (len >= cap) return;
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf + len, cap - len, fmt, ap);
    va_end(ap);
    if (n > 0) len = min(cap - 1, len + n);
  }
  void sep() { if (!first) put(","); first = false; }
  void open(const char *k = nullptr) { sep(); if (k) put("\"%s\":", k); put("{"); first = true; }
  void close() { put("}"); first = false; }
  void num(const char *k, float v, int dec = 1) {
    sep();
    if (isnan(v) || isinf(v)) put("\"%s\":null", k); else put("\"%s\":%.*f", k, dec, v);
  }
  void integer(const char *k, long v) { sep(); put("\"%s\":%ld", k, v); }
  void boolean(const char *k, bool v) { sep(); put("\"%s\":%s", k, v ? "true" : "false"); }
  void str(const char *k, const char *v) {  // v must not contain quotes/backslashes
    sep(); put("\"%s\":\"%s\"", k, v);
  }
  void null(const char *k) { sep(); put("\"%s\":null", k); }
};

const char *driveLock() {
  if (otaActive) return "update";
  if (sensors.battLevel() == 2) return "battery";
  if (!probe.isUp()) return "probe";
  return "";
}

bool obstacleAhead() {
  float d = sensors.distanceCm();
  return cfg.obstacleStop && !isnan(d) && d < OBSTACLE_STOP_CM;
}

// ———————————————— commands ————————————————
// Text protocol, same over WebSocket and GET /api/cmd?c=...
//   j <x> <y>             joystick, -100..100 (+y forward, +x right)
//   stop                  stop motors and freeze the probe
//   probe lower|raise|sample|read|halt|setup|setdown
//   probe jog <deg> | probe nudge <ms> | probe trim <deg>
//   set max|invl|invr|swap|obst <value>
//   cal soildry|soilwet|air|level
//   test left|right|both
void handleCommand(char *line) {
  char *verb = strtok(line, " ");
  char *a1 = strtok(nullptr, " ");
  char *a2 = strtok(nullptr, " ");
  if (!verb) return;

  if (!strcmp(verb, "j") && a1 && a2) {
    if (!*driveLock()) drive.joystick(atoi(a1), atoi(a2));
    return;
  }
  if (!strcmp(verb, "stop")) {
    drive.stopNow();
    ProbeState ps = probe.state();
    if (ps == ProbeState::Lowering || ps == ProbeState::Raising) probe.halt();
    event("Stopped");
    return;
  }
  if (!strcmp(verb, "probe") && a1) {
    bool batteryOk = sensors.battLevel() < 2;
    if (!strcmp(a1, "lower") || !strcmp(a1, "sample")) {
      if (!batteryOk) { event("Battery critical — probe disabled"); return; }
      drive.stopNow();
      if (!strcmp(a1, "sample")) { probe.sample(); event("Taking soil sample…"); }
      else probe.lower();
    } else if (!strcmp(a1, "raise")) probe.raise();
    else if (!strcmp(a1, "read")) {
      if (probe.state() == ProbeState::Down) probe.readNow();
      else event("Lower the probe first");
    }
    else if (!strcmp(a1, "halt")) probe.halt();
    else if (!strcmp(a1, "jog") && a2) { drive.stopNow(); probe.jog(atoi(a2)); }
    else if (!strcmp(a1, "nudge") && a2) { drive.stopNow(); probe.nudge(atoi(a2)); }
    else if (!strcmp(a1, "setup")) { probe.saveUp(); event("Probe UP position saved"); }
    else if (!strcmp(a1, "setdown")) { probe.saveDown(); event("Probe DOWN position saved"); }
    else if (!strcmp(a1, "trim") && a2) probe.setTrimB(atoi(a2));
    return;
  }
  if (!strcmp(verb, "set") && a1 && a2) {
    int v = atoi(a2);
    if (!strcmp(a1, "max")) cfg.maxPower = constrain(v, 10, MAX_POWER_LIMIT_PCT);
    else if (!strcmp(a1, "invl")) cfg.invertL = v;
    else if (!strcmp(a1, "invr")) cfg.invertR = v;
    else if (!strcmp(a1, "swap")) cfg.swapSides = v;
    else if (!strcmp(a1, "obst")) cfg.obstacleStop = v;
    else return;
    cfg.save();
    return;
  }
  if (!strcmp(verb, "cal") && a1) {
    if (!strcmp(a1, "soildry")) { cfg.soilDry = probe.readRawBlocking(); cfg.save(); event("Soil dry point = %u", cfg.soilDry); }
    else if (!strcmp(a1, "soilwet")) { cfg.soilWet = probe.readRawBlocking(); cfg.save(); event("Soil wet point = %u", cfg.soilWet); }
    else if (!strcmp(a1, "air")) {
      if (!sensors.mqPresent()) event("MQ-135 not detected");
      else if (!sensors.mqWarm()) event("MQ-135 still warming up — try again in a minute");
      else { sensors.startMqCalibration(); event("Calibrating air sensor (10 s)…"); }
    }
    else if (!strcmp(a1, "level")) {
      if (sensors.imuPresent()) { sensors.setLevel(); event("Tilt zeroed"); }
      else event("No IMU detected");
    }
    return;
  }
  if (!strcmp(verb, "test") && a1) {
    if (*driveLock()) { event("Can't test motors: %s", driveLock()); return; }
    if (!strcmp(a1, "left")) drive.test(60, 0, 1000);
    else if (!strcmp(a1, "right")) drive.test(0, 60, 1000);
    else if (!strcmp(a1, "both")) drive.test(60, 60, 1000);
    return;
  }
}

// ———————————————— soil samples ————————————————
void recordSample(const SoilReading &r) {
  Sample s{++sampleId, millis() / 1000, r.raw, r.pct, sensors.tempC(), sensors.mqPpm()};
  xSemaphoreTake(stateLock, portMAX_DELAY);
  memmove(&samples[1], &samples[0], sizeof(Sample) * (MAX_SAMPLES - 1));  // newest first
  samples[0] = s;
  if (nSamples < MAX_SAMPLES) nSamples++;
  xSemaphoreGive(stateLock);
  if (isnan(r.pct)) event("Soil sample #%u: raw %u (calibrate dry/wet for %%)", s.id, r.raw);
  else event("Soil sample #%u: %.0f%% moisture", s.id, r.pct);
}

// ———————————————— telemetry ————————————————
void buildStatus(char *out, size_t cap) {
  JsonOut j(out, cap);
  uint32_t now = millis();
  j.open();
  j.str("v", FW_VERSION);
  j.integer("up", now / 1000);
  j.str("rst", resetReason);
  j.integer("bo", brownouts);

  j.open("net");
  j.str("mode", staMode ? "STA" : "AP");
  j.str("ip", (staMode ? WiFi.localIP() : WiFi.softAPIP()).toString().c_str());
  j.integer("rssi", staMode ? WiFi.RSSI() : 0);
  j.integer("clients", staMode ? 0 : WiFi.softAPgetStationNum());
  j.close();

  j.open("bat");
  if (sensors.battPresent()) { j.num("v", sensors.battV(), 2); j.integer("pct", sensors.battPct()); }
  else { j.null("v"); j.null("pct"); }
  j.integer("lvl", sensors.battLevel());
  j.close();

  j.open("drv");
  j.integer("l", drive.left());
  j.integer("r", drive.right());
  j.integer("max", cfg.maxPower);
  j.str("lock", driveLock());
  j.boolean("blocked", obstacleAhead() && drive.commandedForward());
  j.boolean("invl", cfg.invertL);
  j.boolean("invr", cfg.invertR);
  j.boolean("swap", cfg.swapSides);
  j.boolean("obst", cfg.obstacleStop);
  j.close();

  j.open("prb");
  j.str("st", probe.stateName());
  j.num("pos", probe.position(), 1);
  j.integer("up", cfg.probeUp);
  j.integer("down", cfg.probeDown);
  j.integer("trim", cfg.trimB);
  j.boolean("cal", cfg.probeCal);
  j.boolean("cr", PROBE_CONTINUOUS_SERVOS);
  j.close();

  j.open("soil");
  if (nSamples) {
    const Sample &s = samples[0];
    j.integer("id", s.id);
    j.num("pct", s.pct, 1);
    j.integer("raw", s.raw);
    j.integer("age", now / 1000 - s.upS);
  } else {
    j.integer("id", 0);
  }
  j.integer("dry", cfg.soilDry);
  j.integer("wet", cfg.soilWet);
  j.close();

  j.open("air");
  if (sensors.mqPresent()) j.num("v", sensors.mqVolts(), 3); else j.null("v");
  j.num("ppm", sensors.mqWarm() ? sensors.mqPpm() : NAN, 0);
  j.boolean("warm", sensors.mqWarm());
  j.boolean("cal", cfg.mqR0 > 0);
  j.boolean("calib", sensors.mqCalibrating());
  j.close();

  if (sensors.envPresent()) {
    j.open("env");
    j.num("t", sensors.tempC(), 1);
    j.num("p", sensors.pressureHpa(), 1);
    j.close();
  } else j.null("env");

  if (sensors.imuPresent()) {
    j.open("imu");
    j.num("roll", sensors.roll(), 1);
    j.num("pitch", sensors.pitch(), 1);
    j.num("tilt", sensors.tilt(), 1);
    j.close();
  } else j.null("imu");

  j.num("dist", sensors.distanceCm(), 0);

  j.open("cam");
  xSemaphoreTake(stateLock, portMAX_DELAY);
  j.str("ip", camIp);
  j.integer("age", camSeenMs ? (now - camSeenMs) / 1000 : 9999);
  xSemaphoreGive(stateLock);
  j.close();

  j.open("msg");
  j.integer("id", lastMsg.id);
  j.str("t", now - lastMsg.ms < 10000 ? lastMsg.text : "");
  j.close();
  j.close();
}

void publishStatus() {
  static char buf[sizeof(statusJson)];
  buildStatus(buf, sizeof(buf));
  xSemaphoreTake(stateLock, portMAX_DELAY);
  memcpy(statusJson, buf, sizeof(buf));
  xSemaphoreGive(stateLock);
  if (ws.count()) ws.textAll(buf);
}

// ———————————————— web server ————————————————
void enqueue(const char *text, size_t len) {
  Cmd c;
  len = min(len, sizeof(c.text) - 1);
  memcpy(c.text, text, len);
  c.text[len] = 0;
  xQueueSend(cmdQueue, &c, 0);
}

void onWsEvent(AsyncWebSocket *, AsyncWebSocketClient *, AwsEventType type, void *arg, uint8_t *data, size_t len) {
  if (type != WS_EVT_DATA) return;
  auto *info = (AwsFrameInfo *)arg;
  if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT)
    enqueue((const char *)data, len);
}

void sendSamplesJson(AsyncWebServerRequest *req) {
  String out = "[";
  char row[160];
  xSemaphoreTake(stateLock, portMAX_DELAY);
  for (uint8_t i = 0; i < nSamples; i++) {
    const Sample &s = samples[i];
    char pct[12], t[12], ppm[12];
    snprintf(pct, sizeof(pct), isnan(s.pct) ? "null" : "%.1f", s.pct);
    snprintf(t, sizeof(t), isnan(s.tempC) ? "null" : "%.1f", s.tempC);
    snprintf(ppm, sizeof(ppm), isnan(s.ppm) ? "null" : "%.0f", s.ppm);
    snprintf(row, sizeof(row), "%s{\"id\":%lu,\"up\":%lu,\"raw\":%u,\"pct\":%s,\"temp\":%s,\"ppm\":%s}",
             i ? "," : "", (unsigned long)s.id, (unsigned long)s.upS, s.raw, pct, t, ppm);
    out += row;
  }
  xSemaphoreGive(stateLock);
  out += "]";
  req->send(200, "application/json", out);
}

void setupServer() {
  DefaultHeaders::Instance().addHeader("Access-Control-Allow-Origin", "*");
  ws.onEvent(onWsEvent);
  server.addHandler(&ws);

  server.on("/", HTTP_GET, [](AsyncWebServerRequest *req) {
    req->send(200, "text/html; charset=utf-8", (const uint8_t *)INDEX_HTML, strlen(INDEX_HTML));
  });
  server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest *req) {
    xSemaphoreTake(stateLock, portMAX_DELAY);
    String body(statusJson);
    xSemaphoreGive(stateLock);
    req->send(200, "application/json", body);
  });
  server.on("/api/samples", HTTP_GET, sendSamplesJson);
  server.on("/api/cmd", HTTP_GET, [](AsyncWebServerRequest *req) {
    if (!req->hasParam("c")) return req->send(400, "application/json", "{\"error\":\"missing c\"}");
    String c = req->getParam("c")->value();
    enqueue(c.c_str(), c.length());
    req->send(200, "application/json", "{\"ok\":true}");
  });
  // The camera calls this every few seconds: /api/cam/register?ip=192.168.4.2
  server.on("/api/cam/register", HTTP_GET, [](AsyncWebServerRequest *req) {
    String ip = req->hasParam("ip") ? req->getParam("ip")->value() : req->client()->remoteIP().toString();
    xSemaphoreTake(stateLock, portMAX_DELAY);
    strlcpy(camIp, ip.c_str(), sizeof(camIp));
    camSeenMs = millis();
    xSemaphoreGive(stateLock);
    req->send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/health", HTTP_GET, [](AsyncWebServerRequest *req) {
    req->send(200, "application/json", "{\"ok\":true,\"fw\":\"" FW_VERSION "\"}");
  });
  server.onNotFound([](AsyncWebServerRequest *req) { req->send(404, "text/plain", "Not found"); });
  server.begin();
}

// ———————————————— WiFi / OTA ————————————————
void setupWifi() {
  WiFi.persistent(false);
  WiFi.setHostname(HOSTNAME);
  if (strlen(STA_SSID)) {
    Serial.printf("Joining WiFi \"%s\"", STA_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(STA_SSID, STA_PASS);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < STA_TIMEOUT_MS) { delay(250); Serial.print('.'); }
    Serial.println();
    staMode = WiFi.status() == WL_CONNECTED;
  }
  if (staMode) {
    WiFi.setAutoReconnect(true);
    Serial.printf("Connected. Open http://%s  or  http://%s.local\n", WiFi.localIP().toString().c_str(), HOSTNAME);
  } else {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS, AP_CHANNEL, 0, 8);
    Serial.printf("Hotspot \"%s\" (password %s). Open http://%s\n", AP_SSID, AP_PASS, WiFi.softAPIP().toString().c_str());
  }
  WiFi.setSleep(false);  // lower latency for driving

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.onStart([]() { otaActive = true; drive.stopNow(); probe.halt(); });
  ArduinoOTA.onEnd([]() { otaActive = false; });
  ArduinoOTA.onError([](ota_error_t) { otaActive = false; });
  ArduinoOTA.begin();  // also starts mDNS
  MDNS.addService("http", "tcp", 80);
}

void trackResets() {
  esp_reset_reason_t r = esp_reset_reason();
  switch (r) {
    case ESP_RST_POWERON: resetReason = "power-on"; break;
    case ESP_RST_BROWNOUT: resetReason = "brownout"; break;
    case ESP_RST_PANIC: resetReason = "crash"; break;
    case ESP_RST_SW: resetReason = "software"; break;
    case ESP_RST_EXT: resetReason = "reset button"; break;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: resetReason = "watchdog"; break;
    default: resetReason = "other"; break;
  }
  Preferences p;
  p.begin("stats", false);
  brownouts = p.getULong("brownouts", 0) + (r == ESP_RST_BROWNOUT ? 1 : 0);
  p.putULong("brownouts", brownouts);
  p.end();
}

// ———————————————— setup / loop ————————————————
void setup() {
  Serial.begin(115200);
  delay(50);
  Serial.println("\n=== Parakh Rover " FW_VERSION " ===");
  trackResets();
  Serial.printf("Reset reason: %s (brownouts so far: %lu)\n", resetReason, (unsigned long)brownouts);

  cmdQueue = xQueueCreate(16, sizeof(Cmd));
  stateLock = xSemaphoreCreateMutex();
  cfg.load();

  drive.begin();   // first, so the motors are held off as early as possible
  probe.begin();
  sensors.begin();
  setupWifi();
  setupServer();
  event("Rover ready");
}

void loop() {
  ArduinoOTA.handle();

  Cmd c;
  while (xQueueReceive(cmdQueue, &c, 0) == pdTRUE) handleCommand(c.text);

  sensors.update();
  probe.update();
  SoilReading r;
  if (probe.takeResult(r)) recordSample(r);

  uint8_t power = cfg.maxPower;
  if (sensors.battLevel() == 1) power = min<uint8_t>(power, 45);  // battery low: go gentle
  drive.update(power, *driveLock() != 0, obstacleAhead());

  static uint32_t tStatus = 0, tClean = 0;
  uint32_t now = millis();
  if (now - tStatus >= 200) { tStatus = now; publishStatus(); }
  if (now - tClean >= 1000) { tClean = now; ws.cleanupClients(4); }
}
