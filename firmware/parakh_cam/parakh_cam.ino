/*************************************************
 * Parakh Cam — mast camera for the Parakh Rover
 *
 *   http://<cam>:81/stream    live MJPEG (shown in the rover's control page)
 *   http://<cam>/capture      one full-resolution JPEG (?size=vga|svga|xga|sxga|uxga, ?flash=1)
 *   http://<cam>/status       JSON: board, sensor, IP, signal, memory
 *   http://<cam>/control?var=quality&val=10   (framesize, quality, brightness,
 *                             contrast, saturation, vflip, hmirror, led)
 *
 * It joins the rover's WiFi and registers its IP with the rover every few
 * seconds, so the control page finds it automatically.
 * Pick your board and WiFi in config.h. No extra libraries needed.
 *************************************************/
#include <WiFi.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <ArduinoOTA.h>
#include "esp_camera.h"
#include "esp_http_server.h"
#include "img_converters.h"
#include <atomic>
#include "config.h"
#include "camera_pins.h"

#if ESP_ARDUINO_VERSION_MAJOR < 3
#error "Needs Arduino-ESP32 core 3.x"
#endif

static httpd_handle_t webHttpd = nullptr, streamHttpd = nullptr;
static SemaphoreHandle_t camLock;        // one user of the sensor at a time
static std::atomic<int> activeStreams{0};
static const char *sensorName = "unknown";

// Some boards sold as "OV2640" carry a sensor with no built-in JPEG encoder (often
// a GC2145). Those run in RGB565 and the ESP32 encodes JPEG in software instead.
// In RGB565 the driver can't change frame size on the fly (frames must match the
// buffer), so the live view runs at a fixed VGA and /capture briefly restarts the
// camera at the bigger still size, then restarts it at VGA again.
static bool softJpeg = false;
static framesize_t maxSize = CAPTURE_SIZE;     // biggest still we can deliver
static framesize_t streamSize = STREAM_SIZE;
constexpr framesize_t SOFT_MAX_SIZE    = FRAMESIZE_XGA;   // 1024x768 stills
constexpr framesize_t SOFT_STREAM_SIZE = FRAMESIZE_VGA;
constexpr int SOFT_STREAM_Q  = 60;   // software JPEG quality 1..100, higher = better
constexpr int SOFT_CAPTURE_Q = 85;
// The original ESP32 can't always keep up with a raw (RGB565) 1024x768 frame at the
// normal 20 MHz sensor clock, so stills use a slower clock. Live view stays at 20 MHz.
constexpr int XCLK_HZ = 20000000;
constexpr int SOFT_STILL_XCLK_HZ = 10000000;
static char lastCapture[64] = "none yet";   // shown in /status, for troubleshooting

static camera_config_t camCfg = {};
// Image settings, kept here so they survive a camera restart.
static struct { int brightness = 0, contrast = 0, saturation = 0; bool vflip = CAM_VFLIP, hmirror = CAM_HMIRROR; } look;

static void applyLook() {
  sensor_t *s = esp_camera_sensor_get();
  if (!s) return;
  s->set_brightness(s, look.brightness);
  s->set_contrast(s, look.contrast);
  s->set_saturation(s, look.saturation);
  s->set_vflip(s, look.vflip);
  s->set_hmirror(s, look.hmirror);
}

// (Re)start the sensor with buffers for frame size fs. Caller holds camLock (or is setup()).
static bool initCameraAt(framesize_t fs, int xclk = XCLK_HZ) {
  camCfg.frame_size = fs;
  camCfg.xclk_freq_hz = xclk;
  esp_err_t err = esp_camera_init(&camCfg);
  if (err != ESP_OK) return false;
  applyLook();
  return true;
}

// ———————————————— camera ————————————————
bool startCamera() {
  camera_config_t &c = camCfg;
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer = LEDC_TIMER_0;
  c.pin_d0 = Y2_GPIO_NUM; c.pin_d1 = Y3_GPIO_NUM; c.pin_d2 = Y4_GPIO_NUM; c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM; c.pin_d5 = Y7_GPIO_NUM; c.pin_d6 = Y8_GPIO_NUM; c.pin_d7 = Y9_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM; c.pin_pclk = PCLK_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM; c.pin_href = HREF_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM; c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_pwdn = PWDN_GPIO_NUM; c.pin_reset = RESET_GPIO_NUM;
  c.xclk_freq_hz = XCLK_HZ;
  c.pixel_format = PIXFORMAT_JPEG;
  // JPEG buffers are sized for the biggest frame we'll ever ask for.
  c.frame_size = CAPTURE_SIZE;
  c.jpeg_quality = 10;
  c.fb_count = 2;
  c.fb_location = CAMERA_FB_IN_PSRAM;
  c.grab_mode = CAMERA_GRAB_LATEST;
  if (!psramFound()) {
    Serial.println("No PSRAM — enable it in Tools > PSRAM. Falling back to SVGA.");
    c.frame_size = FRAMESIZE_SVGA;
    c.fb_location = CAMERA_FB_IN_DRAM;
    c.fb_count = 1;
    c.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  }
  maxSize = c.frame_size;
  streamSize = psramFound() ? STREAM_SIZE : FRAMESIZE_SVGA;
  esp_err_t err = esp_camera_init(&c);
  if (err == ESP_ERR_NOT_SUPPORTED) {
    // The sensor answered but can't make JPEG: switch to RGB565 + software encoding.
    Serial.println("This sensor has no JPEG encoder; switching to software JPEG.");
    esp_camera_deinit();
    softJpeg = true;
    c.pixel_format = PIXFORMAT_RGB565;
    c.fb_count = 1;
    c.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
    maxSize = psramFound() ? SOFT_MAX_SIZE : FRAMESIZE_QVGA;
    streamSize = psramFound() ? SOFT_STREAM_SIZE : FRAMESIZE_QVGA;
    c.frame_size = streamSize;
    err = esp_camera_init(&c);
  }
  if (err != ESP_OK) {
    Serial.printf("Camera init failed: 0x%x (check the ribbon cable and the board choice in config.h)\n", err);
    return false;
  }
  sensor_t *s = esp_camera_sensor_get();
  camera_sensor_info_t *info = esp_camera_sensor_get_info(&s->id);
  if (info) sensorName = info->name;
  if (s->id.PID == OV3660_PID) {  // OV3660 boots upside down and over-saturated
    look.vflip = !look.vflip;
    look.brightness = 1;
    look.saturation = -2;
  }
#if defined(CAMERA_MODEL_ESP32S3_EYE)
  look.vflip = !look.vflip;
#endif
  applyLook();
  if (!softJpeg) {
    s->set_framesize(s, streamSize);
    s->set_quality(s, STREAM_QUALITY);
  }
  Serial.printf("Camera OK: %s on %s%s\n", sensorName, BOARD_NAME, softJpeg ? " (software JPEG)" : "");
  return true;
}

// Plain on/off, not PWM: the camera's XCLK already uses an LEDC timer that the
// Arduino LEDC allocator doesn't know about, and sharing it kills the image.
void setLed(int level) {
#ifdef LED_GPIO_NUM
  pinMode(LED_GPIO_NUM, OUTPUT);
  digitalWrite(LED_GPIO_NUM, (level > 0) != LED_ACTIVE_LOW ? HIGH : LOW);
#else
  (void)level;
#endif
}

// ———————————————— HTTP: helpers ————————————————
static void cors(httpd_req_t *req) { httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*"); }

static bool queryValue(httpd_req_t *req, const char *key, char *out, size_t n) {
  size_t qlen = httpd_req_get_url_query_len(req);
  if (qlen == 0 || qlen > 200) return false;
  char q[201];
  if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK) return false;
  return httpd_query_key_value(q, key, out, n) == ESP_OK;
}

static framesize_t sizeFromName(const char *n, framesize_t dflt) {
  struct { const char *name; framesize_t fs; } table[] = {
    {"qvga", FRAMESIZE_QVGA}, {"vga", FRAMESIZE_VGA}, {"svga", FRAMESIZE_SVGA}, {"xga", FRAMESIZE_XGA},
    {"hd", FRAMESIZE_HD}, {"sxga", FRAMESIZE_SXGA}, {"uxga", FRAMESIZE_UXGA},
  };
  for (auto &t : table) if (!strcmp(n, t.name)) return t.fs;
  return dflt;
}

// Software JPEG is written straight to the HTTP response in chunks, so big stills
// never need a second full-size buffer.
struct JpgChunk { httpd_req_t *req; size_t len; };
static size_t sendJpgChunk(void *arg, size_t index, const void *data, size_t len) {
  JpgChunk *j = (JpgChunk *)arg;
  if (!index) j->len = 0;
  if (httpd_resp_send_chunk(j->req, (const char *)data, len) != ESP_OK) return 0;
  j->len += len;
  return len;
}

// ———————————————— /capture ————————————————
static esp_err_t captureHandler(httpd_req_t *req) {
  char v[16];
  framesize_t want = psramFound() ? CAPTURE_SIZE : FRAMESIZE_SVGA;
  if (queryValue(req, "size", v, sizeof(v))) want = sizeFromName(v, want);
  if (!psramFound() && want > FRAMESIZE_SVGA) want = FRAMESIZE_SVGA;
  if (want > maxSize) want = maxSize;
  bool flash = queryValue(req, "flash", v, sizeof(v)) && atoi(v);

  xSemaphoreTake(camLock, portMAX_DELAY);
  // Software-JPEG sensors can't resize on the fly: restart the camera at the still size.
  bool restarted = false;
  if (softJpeg && want != streamSize) {
    esp_camera_deinit();
    restarted = initCameraAt(want, SOFT_STILL_XCLK_HZ);
    if (!restarted) {
      Serial.println("Still-size restart failed; using the live-view size");
      want = streamSize;
      initCameraAt(streamSize);
    }
  }
  sensor_t *s = esp_camera_sensor_get();
  framesize_t curSize = s ? (framesize_t)s->status.framesize : streamSize;
  bool resized = !softJpeg && s && want != curSize;
  if (resized) s->set_framesize(s, want);
  if (flash) { setLed(255); delay(150); }
  // Skip frames of the old size, and after a restart a few more while exposure settles.
  // Each failed grab can block for seconds, so give up after a time limit.
  auto grab = [&](int settle) -> camera_fb_t * {
    uint32_t t0 = millis();
    for (int i = 0; i < 6 + settle && millis() - t0 < 8000; i++) {
      camera_fb_t *f = esp_camera_fb_get();
      if (!f) continue;
      if (f->width == resolution[want].width && i >= settle) return f;
      esp_camera_fb_return(f);
    }
    return nullptr;
  };
  camera_fb_t *fb = grab(restarted ? 3 : 0);
  if (!fb && restarted) {
    // The big frame didn't come through: fall back to a live-view-size still.
    Serial.println("No frame at still size; falling back to the live-view size");
    esp_camera_deinit();
    restarted = false;
    want = streamSize;
    if (initCameraAt(streamSize)) fb = grab(2);
  }
  if (fb) snprintf(lastCapture, sizeof(lastCapture), "ok %ux%u", fb->width, fb->height);
  else strlcpy(lastCapture, "failed: no frame", sizeof(lastCapture));
  if (flash) setLed(0);

  esp_err_t res;
  if (!fb) {
    httpd_resp_set_status(req, "503 Service Unavailable");
    cors(req);
    res = httpd_resp_sendstr(req, "capture failed");
  } else {
    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=capture.jpg");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    cors(req);
    if (fb->format == PIXFORMAT_JPEG) {
      res = httpd_resp_send(req, (const char *)fb->buf, fb->len);
    } else {
      JpgChunk j = {req, 0};
      res = frame2jpg_cb(fb, SOFT_CAPTURE_Q, sendJpgChunk, &j) ? ESP_OK : ESP_FAIL;
      httpd_resp_send_chunk(req, nullptr, 0);
    }
    esp_camera_fb_return(fb);
  }
  if (resized) s->set_framesize(s, curSize);
  if (restarted) {
    esp_camera_deinit();
    if (!initCameraAt(streamSize)) Serial.println("Camera restart at live-view size failed");
  }
  xSemaphoreGive(camLock);
  return res;
}

// ———————————————— /stream (port 81) ————————————————
#define PART_BOUNDARY "parakhframe"
static const char *STREAM_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char *STREAM_BOUNDARY = "\r\n--" PART_BOUNDARY "\r\n";
static const char *STREAM_PART = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

// Each viewer gets its own task so the phone and the laptop can both watch.
static void streamTask(void *arg) {
  httpd_req_t *req = (httpd_req_t *)arg;
  httpd_resp_set_type(req, STREAM_TYPE);
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  cors(req);
  char part[64];
  const uint32_t minGapMs = 1000 / MAX_STREAM_FPS;
  uint32_t last = 0;
  while (true) {
    uint32_t now = millis();
    if (now - last < minGapMs) { delay(minGapMs - (now - last)); continue; }
    last = millis();
    xSemaphoreTake(camLock, portMAX_DELAY);
    camera_fb_t *fb = esp_camera_fb_get();
    esp_err_t res = ESP_FAIL;
    const uint8_t *buf = nullptr;
    size_t len = 0;
    uint8_t *soft = nullptr;   // software-encoded frame, freed below
    if (fb && fb->format != PIXFORMAT_JPEG) {
      // Encode, then hand the raw frame back so capture and other viewers aren't held up.
      bool ok = frame2jpg(fb, SOFT_STREAM_Q, &soft, &len);
      esp_camera_fb_return(fb);
      fb = nullptr;
      if (ok) buf = soft;
      xSemaphoreGive(camLock);
    } else if (fb) {
      buf = fb->buf;
      len = fb->len;
    } else {
      xSemaphoreGive(camLock);
    }
    if (buf) {
      size_t hlen = snprintf(part, sizeof(part), STREAM_PART, (unsigned)len);
      res = httpd_resp_send_chunk(req, STREAM_BOUNDARY, strlen(STREAM_BOUNDARY));
      if (res == ESP_OK) res = httpd_resp_send_chunk(req, part, hlen);
      if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char *)buf, len);
    }
    if (fb) {   // camera JPEG path: the frame was sent straight from the camera buffer
      esp_camera_fb_return(fb);
      xSemaphoreGive(camLock);
    }
    free(soft);
    if (res != ESP_OK) break;  // viewer went away (or the camera stopped giving frames)
  }
  httpd_req_async_handler_complete(req);
  activeStreams--;
  vTaskDelete(nullptr);
}

static esp_err_t streamHandler(httpd_req_t *req) {
  if (activeStreams >= MAX_STREAMS) {
    httpd_resp_set_status(req, "503 Service Unavailable");
    cors(req);
    return httpd_resp_sendstr(req, "too many viewers");
  }
  httpd_req_t *copy = nullptr;
  if (httpd_req_async_handler_begin(req, &copy) != ESP_OK) return ESP_FAIL;
  activeStreams++;
  // 8 KB: the software JPEG encoder needs more stack than sending camera JPEG does.
  if (xTaskCreate(streamTask, "stream", 8192, copy, 5, nullptr) != pdPASS) {
    activeStreams--;
    httpd_req_async_handler_complete(copy);
    return ESP_FAIL;
  }
  return ESP_OK;
}

// ———————————————— /status, /control, / ————————————————
static esp_err_t statusHandler(httpd_req_t *req) {
  int fs = -1, q = -1;
  xSemaphoreTake(camLock, portMAX_DELAY);   // the sensor may be mid-restart during a capture
  sensor_t *s = esp_camera_sensor_get();
  if (s) { fs = s->status.framesize; q = softJpeg ? SOFT_STREAM_Q : s->status.quality; }
  xSemaphoreGive(camLock);
  char json[500];
  snprintf(json, sizeof(json),
           "{\"board\":\"%s\",\"sensor\":\"%s\",\"softjpeg\":%s,\"ip\":\"%s\",\"ssid\":\"%s\",\"rssi\":%d,"
           "\"framesize\":%d,\"quality\":%d,\"streams\":%d,\"heap\":%u,\"psram\":%u,\"up\":%lu,"
           "\"lastcapture\":\"%s\"}",
           BOARD_NAME, sensorName, softJpeg ? "true" : "false", WiFi.localIP().toString().c_str(),
           WiFi.SSID().c_str(), WiFi.RSSI(), fs, q, activeStreams.load(),
           (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram(), (unsigned long)(millis() / 1000), lastCapture);
  httpd_resp_set_type(req, "application/json");
  cors(req);
  return httpd_resp_sendstr(req, json);
}

static esp_err_t controlHandler(httpd_req_t *req) {
  char var[24], val[16];
  if (!queryValue(req, "var", var, sizeof(var)) || !queryValue(req, "val", val, sizeof(val))) {
    httpd_resp_send_404(req);
    return ESP_FAIL;
  }
  int v = atoi(val);
  int r = 0;
  xSemaphoreTake(camLock, portMAX_DELAY);
  sensor_t *s = esp_camera_sensor_get();
  if (!s) r = -1;
  else if (!strcmp(var, "framesize")) r = (softJpeg || v < 0 || v > maxSize) ? -1 : s->set_framesize(s, (framesize_t)v);
  else if (!strcmp(var, "quality")) r = softJpeg ? 0 : s->set_quality(s, v);
  else if (!strcmp(var, "brightness")) { look.brightness = v; r = s->set_brightness(s, v); }
  else if (!strcmp(var, "contrast")) { look.contrast = v; r = s->set_contrast(s, v); }
  else if (!strcmp(var, "saturation")) { look.saturation = v; r = s->set_saturation(s, v); }
  else if (!strcmp(var, "vflip")) { look.vflip = v; r = s->set_vflip(s, v); }
  else if (!strcmp(var, "hmirror")) { look.hmirror = v; r = s->set_hmirror(s, v); }
  else if (!strcmp(var, "led")) setLed(v);
  else r = -1;
  xSemaphoreGive(camLock);
  cors(req);
  if (r) { httpd_resp_set_status(req, "400 Bad Request"); return httpd_resp_sendstr(req, "bad var/val"); }
  return httpd_resp_sendstr(req, "ok");
}

static esp_err_t indexHandler(httpd_req_t *req) {
  char html[700];
  String ip = WiFi.localIP().toString();
  snprintf(html, sizeof(html),
           "<!doctype html><meta name=viewport content='width=device-width'><title>Parakh Cam</title>"
           "<body style='margin:0;background:#111;color:#ddd;font:15px system-ui;text-align:center'>"
           "<p>Parakh Cam &middot; %s &middot; %s &middot; <a style=color:#7d7 href=/capture>capture</a> "
           "&middot; <a style=color:#7d7 href=/status>status</a></p>"
           "<img style='max-width:100%%' src='http://%s:81/stream'></body>",
           BOARD_NAME, sensorName, ip.c_str());
  httpd_resp_set_type(req, "text/html");
  return httpd_resp_sendstr(req, html);
}

void startServers() {
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.max_uri_handlers = 8;
  cfg.lru_purge_enable = true;
  cfg.stack_size = 8192;   // /capture may run the software JPEG encoder
  httpd_uri_t uris[] = {
    {"/", HTTP_GET, indexHandler, nullptr},
    {"/capture", HTTP_GET, captureHandler, nullptr},
    {"/status", HTTP_GET, statusHandler, nullptr},
    {"/control", HTTP_GET, controlHandler, nullptr},
  };
  if (httpd_start(&webHttpd, &cfg) == ESP_OK)
    for (auto &u : uris) httpd_register_uri_handler(webHttpd, &u);

  cfg.server_port = 81;
  cfg.ctrl_port += 1;
  cfg.max_open_sockets = MAX_STREAMS + 1;
  httpd_uri_t stream = {"/stream", HTTP_GET, streamHandler, nullptr};
  if (httpd_start(&streamHttpd, &cfg) == ESP_OK) httpd_register_uri_handler(streamHttpd, &stream);
}

// ———————————————— WiFi + rover registration ————————————————
bool tryJoin(const char *ssid, const char *pass, uint32_t ms) {
  if (!strlen(ssid)) return false;
  Serial.printf("Joining \"%s\"", ssid);
  WiFi.disconnect(true);
  delay(100);
  WiFi.begin(ssid, pass);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < ms) { delay(250); Serial.print('.'); }
  Serial.println(WiFi.status() == WL_CONNECTED ? " ok" : " no");
  return WiFi.status() == WL_CONNECTED;
}

void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setSleep(false);
  while (!tryJoin(STA_SSID, STA_PASS, 10000) && !tryJoin(ROVER_AP_SSID, ROVER_AP_PASS, 10000)) {}
  Serial.printf("Camera at http://%s  (stream on :81/stream)\n", WiFi.localIP().toString().c_str());
  MDNS.end();
  if (MDNS.begin(HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
    MDNS.enableArduino(3232, true);   // lets the Arduino IDE list the camera as a network port
  }
}

// On the rover's hotspot the rover is the gateway; on other networks find it by mDNS.
IPAddress roverAddress() {
  if (WiFi.SSID() == ROVER_AP_SSID) return WiFi.gatewayIP();
  return MDNS.queryHost(ROVER_HOST, 1500);
}

bool registerWithRover() {
  IPAddress rover = roverAddress();
  if (rover == IPAddress(0, 0, 0, 0)) return false;
  HTTPClient http;
  String url = "http://" + rover.toString() + "/api/cam/register?ip=" + WiFi.localIP().toString();
  http.setConnectTimeout(1500);
  http.setTimeout(1500);
  if (!http.begin(url)) return false;
  int code = http.GET();
  http.end();
  return code == 200;
}

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println("\n=== Parakh Cam ===");
  camLock = xSemaphoreCreateMutex();
  if (!startCamera()) {
    delay(5000);
    ESP.restart();
  }
  connectWifi();
  startServers();
  // Wireless updates: Arduino IDE > Port > parakh-cam (network), password OTA_PASS.
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.setMdnsEnabled(false);   // MDNS is already started in connectWifi()
  ArduinoOTA.onStart([]() { xSemaphoreTake(camLock, portMAX_DELAY); esp_camera_deinit(); });
  ArduinoOTA.onError([](ota_error_t) { ESP.restart(); });   // camera was stopped: start clean
  ArduinoOTA.begin();
}

void loop() {
  ArduinoOTA.handle();
  static uint32_t nextReg = 0;
  static bool registered = false;
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi lost — reconnecting");
    connectWifi();
    registered = false;
    nextReg = 0;
  }
  if (millis() >= nextReg) {
    bool ok = registerWithRover();
    if (ok && !registered) Serial.println("Registered with the rover");
    registered = ok;
    nextReg = millis() + (ok ? 15000 : 4000);
  }
  delay(200);
}
