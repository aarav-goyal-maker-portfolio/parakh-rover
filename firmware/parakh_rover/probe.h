#pragma once
/*************************************************
 * Soil probe: a double-sided rack driven by two SG90 pinions, plus the HD-38
 * resistive moisture rods on the end of the rack.
 *
 * sample(): lower → settle → read moisture → raise, without blocking loop().
 * The drive is locked whenever the probe is not fully up, so the rover can't
 * drive off with the rods still in the ground.
 *************************************************/
#include <algorithm>
#include "config.h"
#include "settings.h"

enum class ProbeState : uint8_t { Up, Lowering, Settling, Reading, Down, Raising, Jog };

struct SoilReading {
  uint16_t raw;
  float pct;
};

class Probe {
 public:
  void begin() {
    if (PIN_SOIL_PWR >= 0) {
      pinMode(PIN_SOIL_PWR, OUTPUT);
      digitalWrite(PIN_SOIL_PWR, LOW);
    }
    analogSetPinAttenuation(PIN_SOIL_AO, ADC_11db);
    ledcAttach(PIN_SERVO_A, 50, SERVO_BITS);
    ledcAttach(PIN_SERVO_B, 50, SERVO_BITS);
    pos_ = target_ = cfg.probeUp;
    if (PROBE_CONTINUOUS_SERVOS) relax();
    else writeAngles();
    state_ = ProbeState::Up;
    lastMs_ = millis();
  }

  // ——— commands ———
  void lower() { autoSample_ = false; goDown(); }
  void sample() {
    autoSample_ = true;
    if (state_ == ProbeState::Down) startSettle(300);
    else goDown();
  }
  void readNow() {  // read where it is (probe already down)
    if (state_ != ProbeState::Down) return;
    autoSample_ = false;
    startSettle(300);
  }
  void raise() {
    soilPower(false);
    autoSample_ = false;
    if (PROBE_CONTINUOUS_SERVOS) runCR(-1, PROBE_CR_UP_MS * max(est_, 0.15f));
    else target_ = cfg.probeUp;
    state_ = ProbeState::Raising;
  }
  void halt() {
    soilPower(false);
    autoSample_ = false;
    if (PROBE_CONTINUOUS_SERVOS) relax();
    else target_ = pos_;
    state_ = ProbeState::Jog;
  }
  // Calibration: move to an angle (positional servos) or nudge for ms (+ = down).
  void jog(int deg) {
    if (PROBE_CONTINUOUS_SERVOS) return;
    target_ = constrain(deg, 0, 180);
    state_ = ProbeState::Jog;
  }
  void nudge(int ms) {
    if (!PROBE_CONTINUOUS_SERVOS) return;
    runCR(ms > 0 ? 1 : -1, abs(ms));
    state_ = ProbeState::Jog;
  }
  void saveUp() {
    if (PROBE_CONTINUOUS_SERVOS) { est_ = 0; state_ = ProbeState::Up; return; }
    cfg.probeUp = (uint8_t)lroundf(pos_);
    cfg.probeCal = true;
    cfg.save();
    state_ = ProbeState::Up;
  }
  void saveDown() {
    if (PROBE_CONTINUOUS_SERVOS) { est_ = 1; state_ = ProbeState::Down; return; }
    cfg.probeDown = (uint8_t)lroundf(pos_);
    cfg.probeCal = true;
    cfg.save();
    state_ = ProbeState::Down;
  }
  void setTrimB(int deg) {
    cfg.trimB = constrain(deg, -30, 30);
    cfg.save();
    if (!PROBE_CONTINUOUS_SERVOS) writeAngles();
  }

  // Blocking raw read for calibration (probe in dry air / in water).
  uint16_t readRawBlocking() {
    soilPower(true);
    delay(200);
    for (auto &s : buf_) { s = analogRead(PIN_SOIL_AO); delay(4); }
    soilPower(state_ == ProbeState::Settling || state_ == ProbeState::Reading);
    return median();
  }

  // ——— run from loop() ———
  void update() {
    uint32_t now = millis();
    float dt = (now - lastMs_) / 1000.0f;
    lastMs_ = now;

    bool arrived;
    if (PROBE_CONTINUOUS_SERVOS) {
      arrived = updateCR(now);
    } else {
      float step = PROBE_DEG_PER_SEC * dt;
      if (pos_ < target_) pos_ = min(pos_ + step, target_);
      else if (pos_ > target_) pos_ = max(pos_ - step, target_);
      writeAngles();
      arrived = fabsf(pos_ - target_) < 0.01f;
    }

    switch (state_) {
      case ProbeState::Lowering:
        if (arrived) {
          if (autoSample_) startSettle(PROBE_SETTLE_MS);
          else state_ = ProbeState::Down;
        }
        break;
      case ProbeState::Raising:
        if (arrived) state_ = ProbeState::Up;
        break;
      case ProbeState::Settling:
        if (now - phaseMs_ >= settleMs_) {
          state_ = ProbeState::Reading;
          nRead_ = 0;
          phaseMs_ = now;
        }
        break;
      case ProbeState::Reading:
        if (now - phaseMs_ >= 20) {
          phaseMs_ = now;
          buf_[nRead_++] = analogRead(PIN_SOIL_AO);
          if (nRead_ == N_READ) finishReading();
        }
        break;
      default:
        break;
    }
  }

  // True once per completed reading.
  bool takeResult(SoilReading &out) {
    if (!haveResult_) return false;
    haveResult_ = false;
    out = result_;
    return true;
  }

  float pctFromRaw(uint16_t raw) const {
    float span = (float)cfg.soilDry - (float)cfg.soilWet;
    if (fabsf(span) < 50) return NAN;
    return constrain(((float)cfg.soilDry - raw) / span * 100.0f, 0.0f, 100.0f);
  }

  ProbeState state() const { return state_; }
  bool isUp() const { return state_ == ProbeState::Up; }
  float position() const { return PROBE_CONTINUOUS_SERVOS ? est_ * 100.0f : pos_; }
  const char *stateName() const {
    switch (state_) {
      case ProbeState::Up: return "up";
      case ProbeState::Lowering: return "lowering";
      case ProbeState::Settling: return "settling";
      case ProbeState::Reading: return "reading";
      case ProbeState::Down: return "down";
      case ProbeState::Raising: return "raising";
      default: return "manual";
    }
  }

 private:
  static constexpr uint8_t SERVO_BITS = 16;
  static constexpr uint8_t N_READ = 15;

  void goDown() {
    if (PROBE_CONTINUOUS_SERVOS) runCR(1, PROBE_CR_DOWN_MS * max(1.0f - est_, 0.15f));
    else target_ = cfg.probeDown;
    state_ = ProbeState::Lowering;
  }

  void startSettle(uint32_t ms) {
    soilPower(true);
    settleMs_ = ms;
    phaseMs_ = millis();
    state_ = ProbeState::Settling;
  }

  void finishReading() {
    soilPower(false);
    result_.raw = median();
    result_.pct = pctFromRaw(result_.raw);
    haveResult_ = true;
    if (autoSample_) raise();
    else state_ = ProbeState::Down;
  }

  uint16_t median() {
    uint16_t tmp[N_READ];
    memcpy(tmp, buf_, sizeof(tmp));
    std::sort(tmp, tmp + N_READ);
    return tmp[N_READ / 2];
  }

  void soilPower(bool on) {
    if (PIN_SOIL_PWR >= 0) digitalWrite(PIN_SOIL_PWR, on ? HIGH : LOW);
  }

  // ——— servo output ———
  static uint32_t usToDuty(uint32_t us) { return us * ((1u << SERVO_BITS) - 1) / 20000; }
  static uint32_t degToUs(float deg) {
    return SERVO_MIN_US + (uint32_t)((SERVO_MAX_US - SERVO_MIN_US) * constrain(deg, 0.0f, 180.0f) / 180.0f);
  }

  void writeAngles() {
    float b = (SERVO_B_MIRRORED ? 180.0f - pos_ : pos_) + cfg.trimB;
    ledcWrite(PIN_SERVO_A, usToDuty(degToUs(pos_)));
    ledcWrite(PIN_SERVO_B, usToDuty(degToUs(b)));
  }

  // Continuous-rotation servos: dir +1 = down, -1 = up, for ms milliseconds.
  void runCR(int dir, uint32_t ms) {
    int offset = (int)(500 * PROBE_CR_SPEED / 100) * dir;
    uint32_t a = 1500 + offset;
    uint32_t b = SERVO_B_MIRRORED ? 1500 - offset : 1500 + offset;
    ledcWrite(PIN_SERVO_A, usToDuty(a));
    ledcWrite(PIN_SERVO_B, usToDuty(b));
    crDir_ = dir;
    crStartMs_ = millis();
    crRunMs_ = ms;
  }
  bool updateCR(uint32_t now) {
    if (crDir_ == 0) return true;
    uint32_t ran = now - crStartMs_;
    if (ran < crRunMs_) return false;
    float full = crDir_ > 0 ? PROBE_CR_DOWN_MS : PROBE_CR_UP_MS;
    est_ = constrain(est_ + crDir_ * (crRunMs_ / full), 0.0f, 1.0f);
    relax();
    return true;
  }
  void relax() {  // no pulses: servos stop and go limp
    ledcWrite(PIN_SERVO_A, 0);
    ledcWrite(PIN_SERVO_B, 0);
    crDir_ = 0;
  }

  ProbeState state_ = ProbeState::Up;
  bool autoSample_ = false;
  float pos_ = 90, target_ = 90;  // servo A angle
  float est_ = 0;                 // continuous mode: 0 = up, 1 = down (estimated)
  int crDir_ = 0;
  uint32_t crStartMs_ = 0, crRunMs_ = 0;
  uint32_t lastMs_ = 0, phaseMs_ = 0, settleMs_ = 0;
  uint16_t buf_[N_READ] = {};
  uint8_t nRead_ = 0;
  SoilReading result_{};
  bool haveResult_ = false;
};
