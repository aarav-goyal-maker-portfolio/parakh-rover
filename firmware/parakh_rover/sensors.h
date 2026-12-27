#pragma once
/*************************************************
 * Environment sensors. Each one is optional: anything that isn't wired up
 * just reports null, so you can bring sensors online one at a time.
 *   battery   GPIO36 divider        MQ-135   GPIO35 (ADC1)
 *   BMP280    I2C 21/22 or 19/18    MPU-6500 I2C 21/22 (tilt)
 *   HC-SR04   TRIG 2 / ECHO 4 (interrupt-timed, never blocks loop())
 *************************************************/
#include <Wire.h>
#include <Adafruit_BMP280.h>
#include "config.h"
#include "settings.h"

namespace us_isr {
volatile uint32_t riseUs = 0, widthUs = 0;
volatile bool done = false;
void ARDUINO_ISR_ATTR onEcho() {
  uint32_t t = micros();
  if (digitalRead(PIN_US_ECHO)) riseUs = t;
  else { widthUs = t - riseUs; done = true; }
}
}  // namespace us_isr

class Sensors {
 public:
  void begin() {
    analogReadResolution(12);
    analogSetPinAttenuation(PIN_BATT, ADC_11db);
    analogSetPinAttenuation(PIN_MQ_AO, ADC_11db);

    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 100000);
    bmp_ = findBmp(bmp0_);
    if (!bmp_) {
      Wire1.begin(PIN_I2C2_SDA, PIN_I2C2_SCL, 100000);
      bmp_ = findBmp(bmp1_);
      if (!bmp_) Wire1.end();
    }
    if (bmp_) {
      bmp_->setSampling(Adafruit_BMP280::MODE_NORMAL, Adafruit_BMP280::SAMPLING_X2,
                        Adafruit_BMP280::SAMPLING_X16, Adafruit_BMP280::FILTER_X16,
                        Adafruit_BMP280::STANDBY_MS_500);
    }
    imuAddr_ = findImu();

    if (PIN_US_TRIG >= 0 && PIN_US_ECHO >= 0) {
      pinMode(PIN_US_TRIG, OUTPUT);
      digitalWrite(PIN_US_TRIG, LOW);
      pinMode(PIN_US_ECHO, INPUT_PULLDOWN);
      attachInterrupt(PIN_US_ECHO, us_isr::onEcho, CHANGE);
    }
    bootMs_ = millis();

    Serial.printf("BMP280: %s   IMU: %s\n", bmp_ ? "found" : "not found",
                  imuAddr_ ? "found" : "not found");
  }

  void update() {
    uint32_t now = millis();
    if (now - tBatt_ >= 100) { tBatt_ = now; readBattery(); }
    if (now - tMq_ >= 500) { tMq_ = now; readMq(); }
    if (bmp_ && now - tBmp_ >= 2000) {
      tBmp_ = now;
      tempC_ = bmp_->readTemperature();
      pressHpa_ = bmp_->readPressure() / 100.0f;
    }
    if (imuAddr_ && now - tImu_ >= 50) { tImu_ = now; readImu(); }
    if (PIN_US_TRIG >= 0) updateUltrasonic(now);
  }

  // ——— battery ———
  float battV() const { return battV_; }
  float battSlowV() const { return battSlow_; }
  // Below 2.5 V/cell it can't be a pack that's running the rover: the divider
  // isn't fitted and GPIO36 is floating, so don't let noise lock the motors.
  bool battPresent() const { return battV_ > BATT_CELLS * 2.5f; }
  int battPct() const {
    if (!battPresent()) return -1;
    static const float v[] = {3.00, 3.30, 3.50, 3.60, 3.70, 3.80, 3.90, 4.00, 4.10, 4.20};
    static const float p[] = {0, 3, 10, 20, 35, 50, 65, 78, 90, 100};
    float c = battSlow_ / BATT_CELLS;
    if (c <= v[0]) return 0;
    for (int i = 1; i < 10; i++)
      if (c <= v[i]) return (int)(p[i - 1] + (p[i] - p[i - 1]) * (c - v[i - 1]) / (v[i] - v[i - 1]));
    return 100;
  }
  // 0 ok, 1 low, 2 critical. Uses the slow average so motor sag doesn't trip it.
  int battLevel() const {
    if (!battPresent() || millis() - bootMs_ < 3000) return 0;
    float c = battSlow_ / BATT_CELLS;
    return c < CELL_CRIT_V ? 2 : c < CELL_LOW_V ? 1 : 0;
  }

  // ——— MQ-135 ———
  bool mqPresent() const { return mqV_ > 0.05f; }
  bool mqWarm() const { return millis() - bootMs_ > MQ_WARMUP_MS; }
  float mqVolts() const { return mqV_; }
  float mqRs() const { return mqPresent() ? MQ_RL_KOHM * (MQ_VC - mqV_) / mqV_ : NAN; }
  float mqRatio() const { return cfg.mqR0 > 0 ? mqRs() / cfg.mqR0 : NAN; }
  // Rough CO2-equivalent from the datasheet curve (same a/b as your old sketch).
  // Only meaningful after "Calibrate in clean air" and warm-up.
  float mqPpm() const {
    float r = mqRatio();
    return isnan(r) || r <= 0 ? NAN : 110.47f * powf(r, -2.862f);
  }
  void startMqCalibration() { calN_ = 0; calSum_ = 0; calibrating_ = true; }
  bool mqCalibrating() const { return calibrating_; }

  // ——— BMP280 ———
  bool envPresent() const { return bmp_ != nullptr; }
  float tempC() const { return tempC_; }
  float pressureHpa() const { return pressHpa_; }

  // ——— IMU ———
  bool imuPresent() const { return imuAddr_ != 0; }
  float roll() const { return roll_ - cfg.roll0; }
  float pitch() const { return pitch_ - cfg.pitch0; }
  float tilt() const { return imuPresent() ? max(fabsf(roll()), fabsf(pitch())) : NAN; }
  void setLevel() { cfg.roll0 = roll_; cfg.pitch0 = pitch_; cfg.save(); }

  // ——— ultrasonic ———
  float distanceCm() const { return distCm_; }  // NAN = nothing in range / not fitted

 private:
  void readBattery() {
    uint32_t mv = 0;
    for (int i = 0; i < 4; i++) mv += analogReadMilliVolts(PIN_BATT);
    float v = mv / 4.0f / 1000.0f * BATT_DIVIDER * BATT_CAL;
    if (battV_ == 0) battV_ = battSlow_ = v;
    battV_ += (v - battV_) * 0.2f;       // ~0.5 s
    battSlow_ += (v - battSlow_) * 0.02f;  // ~5 s
  }

  void readMq() {
    uint32_t mv = 0;
    for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_MQ_AO);
    float v = mv / 8.0f / 1000.0f * MQ_DIVIDER;
    mqV_ = mqV_ == 0 ? v : mqV_ + (v - mqV_) * 0.3f;
    if (calibrating_ && mqPresent()) {
      calSum_ += mqRs();
      if (++calN_ >= 20) {  // 10 s of readings
        cfg.mqR0 = calSum_ / calN_ / 3.6f;  // Rs/R0 = 3.6 in clean air (datasheet)
        cfg.save();
        calibrating_ = false;
      }
    }
  }

  Adafruit_BMP280 *findBmp(Adafruit_BMP280 &b) {
    for (uint8_t addr : {0x76, 0x77})
      for (uint8_t chip : {0x58, 0x60})  // BMP280, or BME280 (temp/pressure only)
        if (b.begin(addr, chip)) return &b;
    return nullptr;
  }

  uint8_t findImu() {
    for (uint8_t addr : {0x68, 0x69}) {
      Wire.beginTransmission(addr);
      Wire.write(0x75);  // WHO_AM_I
      if (Wire.endTransmission(false) != 0) continue;
      if (Wire.requestFrom(addr, (uint8_t)1) != 1) continue;
      uint8_t id = Wire.read();
      if (id == 0x68 || id == 0x70 || id == 0x71 || id == 0x73) {  // 6050 / 6500 / 9250 / 9255
        writeReg(addr, 0x6B, 0x00);  // wake
        writeReg(addr, 0x1C, 0x00);  // ±2 g
        writeReg(addr, 0x1A, 0x04);  // ~20 Hz low-pass: ignores motor vibration
        return addr;
      }
    }
    return 0;
  }
  static void writeReg(uint8_t addr, uint8_t reg, uint8_t val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(val);
    Wire.endTransmission();
  }
  void readImu() {
    Wire.beginTransmission(imuAddr_);
    Wire.write(0x3B);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(imuAddr_, (uint8_t)6) != 6) return;
    int16_t ax = (Wire.read() << 8) | Wire.read();
    int16_t ay = (Wire.read() << 8) | Wire.read();
    int16_t az = (Wire.read() << 8) | Wire.read();
    float r = atan2f(ay, az) * 57.2958f;
    float p = atan2f(-ax, sqrtf((float)ay * ay + (float)az * az)) * 57.2958f;
    if (!imuInit_) { roll_ = r; pitch_ = p; imuInit_ = true; }
    roll_ += (r - roll_) * 0.15f;
    pitch_ += (p - pitch_) * 0.15f;
  }

  void updateUltrasonic(uint32_t now) {
    if (us_isr::done) {
      uint32_t w = us_isr::widthUs;
      us_isr::done = false;
      float d = w / 58.0f;
      distCm_ = (d > 2 && d < 400) ? d : NAN;
      lastEchoMs_ = now;
    }
    if (now - lastEchoMs_ > 500) distCm_ = NAN;  // sensor missing or nothing in range
    if (now - tUs_ >= 70) {
      tUs_ = now;
      digitalWrite(PIN_US_TRIG, HIGH);
      delayMicroseconds(10);
      digitalWrite(PIN_US_TRIG, LOW);
    }
  }

  Adafruit_BMP280 bmp0_{&Wire}, bmp1_{&Wire1};
  Adafruit_BMP280 *bmp_ = nullptr;
  uint8_t imuAddr_ = 0;
  bool imuInit_ = false;

  float battV_ = 0, battSlow_ = 0;
  float mqV_ = 0;
  bool calibrating_ = false;
  int calN_ = 0;
  float calSum_ = 0;
  float tempC_ = NAN, pressHpa_ = NAN;
  float roll_ = 0, pitch_ = 0;
  float distCm_ = NAN;
  uint32_t bootMs_ = 0, tBatt_ = 0, tMq_ = 0, tBmp_ = 0, tImu_ = 0, tUs_ = 0, lastEchoMs_ = 0;
};
