#pragma once
/*************************************************
 * Skid-steer drive: 3 motors per side, both L298Ns' channel A = left side,
 * channel B = right side (control pins tied together per side).
 * Commands are -100..100 per side; the rover ramps toward them (soft start,
 * which also stops the motor inrush from browning out the ESP32).
 *************************************************/
#include "config.h"
#include "settings.h"

class Drive {
 public:
  void begin() {
    for (uint8_t p : {PIN_L_IN1, PIN_L_IN2, PIN_R_IN1, PIN_R_IN2}) {
      pinMode(p, OUTPUT);
      digitalWrite(p, LOW);
    }
    ledcAttach(PIN_L_EN, MOTOR_PWM_HZ, PWM_BITS);
    ledcAttach(PIN_R_EN, MOTOR_PWM_HZ, PWM_BITS);
    ledcWrite(PIN_L_EN, 0);
    ledcWrite(PIN_R_EN, 0);
    lastUpdateMs_ = millis();
  }

  // Joystick: +y = forward, +x = turn right. Both -100..100.
  void joystick(int x, int y) {
    x = constrain(x, -100, 100);
    y = constrain(y, -100, 100);
    int l = y + x, r = y - x;
    int m = max(abs(l), abs(r));
    if (m > 100) { l = l * 100 / m; r = r * 100 / m; }
    setTarget(l, r);
  }

  void setTarget(int l, int r) {
    if (millis() < testUntilMs_) return;  // a motor test is running
    tgtL_ = constrain(l, -100, 100);
    tgtR_ = constrain(r, -100, 100);
    lastCmdMs_ = millis();
  }

  // Run one side (or both) briefly so you can check wiring/directions.
  void test(int l, int r, uint32_t ms) {
    tgtL_ = l; tgtR_ = r;
    testUntilMs_ = millis() + ms;
    lastCmdMs_ = millis();
  }

  void stopNow() {
    tgtL_ = tgtR_ = 0;
    curL_ = curR_ = 0;
    testUntilMs_ = 0;
    output(0, 0, 0);
  }

  // powerPct: duty cap for full stick. locked: no motion allowed.
  // blockForward: obstacle ahead — keep turning/reversing, drop the forward part.
  void update(uint8_t powerPct, bool locked, bool blockForward) {
    uint32_t now = millis();
    float dt = (now - lastUpdateMs_) / 1000.0f;
    lastUpdateMs_ = now;

    bool testing = now < testUntilMs_;
    if (!testing && now - lastCmdMs_ > DEADMAN_MS) tgtL_ = tgtR_ = 0;
    if (testUntilMs_ && !testing) { testUntilMs_ = 0; tgtL_ = tgtR_ = 0; }

    float tl = tgtL_, tr = tgtR_;
    if (locked) {
      tl = tr = 0;
      curL_ = curR_ = 0;  // no ramp-down: stop right away
    }
    if (blockForward) {
      float fwd = (tl + tr) / 2;
      if (fwd > 0) { tl -= fwd; tr -= fwd; }
    }

    float step = RAMP_PCT_PER_SEC * dt;
    curL_ = approach(curL_, tl, step);
    curR_ = approach(curR_, tr, step);
    output(curL_, curR_, powerPct);
  }

  int left() const { return (int)lroundf(curL_); }
  int right() const { return (int)lroundf(curR_); }
  bool moving() const { return fabsf(curL_) > 0.5f || fabsf(curR_) > 0.5f; }
  bool commandedForward() const { return tgtL_ + tgtR_ > 0; }

 private:
  static constexpr uint8_t PWM_BITS = 10;
  static constexpr uint32_t PWM_MAX = (1u << PWM_BITS) - 1;

  static float approach(float cur, float tgt, float step) {
    if (cur < tgt) return min(cur + step, tgt);
    if (cur > tgt) return max(cur - step, tgt);
    return cur;
  }

  void output(float l, float r, uint8_t powerPct) {
    if (cfg.swapSides) { float t = l; l = r; r = t; }
    side(l, PIN_L_IN1, PIN_L_IN2, PIN_L_EN, cfg.invertL, powerPct);
    side(r, PIN_R_IN1, PIN_R_IN2, PIN_R_EN, cfg.invertR, powerPct);
  }

  static void side(float pct, uint8_t inA, uint8_t inB, uint8_t en, bool invert, uint8_t powerPct) {
    if (invert) pct = -pct;
    float mag = fabsf(pct);
    if (mag < 0.5f || powerPct == 0) {           // coast
      digitalWrite(inA, LOW);
      digitalWrite(inB, LOW);
      ledcWrite(en, 0);
      return;
    }
    digitalWrite(inA, pct > 0 ? HIGH : LOW);
    digitalWrite(inB, pct > 0 ? LOW : HIGH);
    // Map 1..100 % stick onto MIN_DUTY..powerPct so small inputs still move.
    float lo = min<float>(MIN_DUTY_PCT, powerPct);
    float duty = lo + (powerPct - lo) * (mag / 100.0f);
    ledcWrite(en, (uint32_t)(duty * PWM_MAX / 100.0f));
  }

  float curL_ = 0, curR_ = 0;
  int tgtL_ = 0, tgtR_ = 0;
  uint32_t lastCmdMs_ = 0, lastUpdateMs_ = 0, testUntilMs_ = 0;
};
