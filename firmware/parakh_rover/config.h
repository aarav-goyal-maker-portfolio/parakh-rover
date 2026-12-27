#pragma once
/*************************************************
 * Parakh Rover — everything you are likely to change lives in this file.
 * Pin numbers are ESP32 GPIO numbers (the "D14" labels on the DevKit V1).
 *
 * Board: "ESP32 Dev Module" (ESP32 DevKit V1), Arduino-ESP32 core 3.x
 *************************************************/
#include <Arduino.h>

#define FW_VERSION "2026.11-1"

// ———————————————— WiFi ————————————————
// The rover first tries to join STA_SSID (home WiFi or a phone hotspot) so the
// laptop keeps internet. If STA_SSID is blank, or it can't connect within
// STA_TIMEOUT_MS, the rover makes its own hotspot instead:
//   join "Parakh-Rover" (password below) and open http://192.168.4.1
#define STA_SSID ""
#define STA_PASS ""
#define AP_SSID  "Parakh-Rover"
#define AP_PASS  "parakh123"       // 8+ characters
#define HOSTNAME "parakh-rover"    // http://parakh-rover.local on laptops
#define OTA_PASS "parakh-ota"      // wireless upload password (Arduino IDE > Port > network)
constexpr uint32_t STA_TIMEOUT_MS = 12000;
constexpr uint8_t  AP_CHANNEL     = 6;

// ———————————————— Drive: 2x L298N, both boards tied per side ————————————————
// Same pins as your Aug-2025 sketch (sketch_aug12c), so the motor wiring stays.
constexpr uint8_t PIN_L_EN  = 14;  // ENA on both L298Ns  (left PWM)
constexpr uint8_t PIN_L_IN1 = 27;  // IN1 on both
constexpr uint8_t PIN_L_IN2 = 26;  // IN2 on both
constexpr uint8_t PIN_R_EN  = 25;  // ENB on both L298Ns  (right PWM)
constexpr uint8_t PIN_R_IN1 = 32;  // IN3 on both
constexpr uint8_t PIN_R_IN2 = 33;  // IN4 on both

// Matches what sketch_aug12c ended up doing for "W = forward". These are only
// defaults: Settings > Motors can flip them without reflashing.
constexpr bool DEFAULT_INVERT_LEFT  = false;
constexpr bool DEFAULT_INVERT_RIGHT = true;

// TT gear motors are 3–6 V parts and the pack is 12.6 V when full, so the
// PWM duty is capped to keep the average motor voltage near 6 V.
constexpr uint8_t  DEFAULT_MAX_POWER_PCT = 60;
constexpr uint8_t  MAX_POWER_LIMIT_PCT   = 100;  // the UI slider stops here (above 80 % only for a weak battery)
constexpr uint8_t  MIN_DUTY_PCT          = 22;   // below this the motors only hum
constexpr uint32_t MOTOR_PWM_HZ          = 1000; // L298N is slow; 1 kHz keeps low-speed torque
constexpr uint16_t RAMP_PCT_PER_SEC      = 300;  // soft start: 0→100 % in ~0.33 s
constexpr uint32_t DEADMAN_MS            = 500;  // stop if the controller goes quiet

// ———————————————— Soil probe: rack & pinion on 2x SG90 ————————————————
constexpr uint8_t PIN_SERVO_A = 16;   // pinion on one side of the rack
constexpr uint8_t PIN_SERVO_B = 17;   // pinion on the other side
// The pinions sit on opposite sides of the rack, so they have to turn opposite
// ways: with both servos mounted the same way round, B = 180° − A.
// Set false if B ends up fighting A (buzzing, rack not moving).
constexpr bool SERVO_B_MIRRORED = true;
// Normal SG90s hold an angle. If yours are the "360°" kind (they keep spinning
// when told to go to an angle), set this true and the probe runs on timers.
constexpr bool PROBE_CONTINUOUS_SERVOS = false;
constexpr uint16_t SERVO_MIN_US = 500;
constexpr uint16_t SERVO_MAX_US = 2400;
// Conservative first-boot travel. Calibrate the real top/bottom from
// Settings > Probe; the result is saved on the rover.
constexpr uint8_t  DEFAULT_PROBE_UP_DEG   = 60;
constexpr uint8_t  DEFAULT_PROBE_DOWN_DEG = 120;
constexpr uint16_t PROBE_DEG_PER_SEC      = 60;    // slow = gentler on gears and soil
constexpr uint32_t PROBE_SETTLE_MS        = 1500;  // wait in the soil before reading
// Continuous-rotation servos only:
constexpr uint32_t PROBE_CR_DOWN_MS = 2500;
constexpr uint32_t PROBE_CR_UP_MS   = 2800;   // a bit longer: lifting is slower
constexpr uint8_t  PROBE_CR_SPEED   = 60;     // % of full speed

// ———————————————— Sensors ————————————————
// Analog inputs must be ADC1 pins (GPIO 32–39). ADC2 pins (GPIO 0, 2, 4, 12–15,
// 25–27) stop working the moment WiFi is on.
constexpr int8_t PIN_SOIL_AO  = 34;  // HD-38 soil probe board AO (unchanged)
constexpr int8_t PIN_SOIL_PWR = 5;   // HD-38 board VCC: powered only while reading so the
                                     // rods don't corrode. -1 if VCC is wired to 3V3.
constexpr int8_t PIN_MQ_AO    = 35;  // MQ-135 AO through a 10k/20k divider (old sketch used
                                     // GPIO14 — ADC2, and now the left motor PWM)
constexpr float  MQ_DIVIDER   = (10.0f + 20.0f) / 20.0f;  // set 1.0 if no divider
constexpr float  MQ_VC        = 5.0f;    // MQ module supply
constexpr float  MQ_RL_KOHM   = 10.0f;   // load resistor on the module (cancels out after calibration)
constexpr uint32_t MQ_WARMUP_MS = 120000;

constexpr int8_t PIN_BATT     = 36;  // VP. Battery+ → 100k → GPIO36 → 22k → GND
constexpr float  BATT_DIVIDER = (100.0f + 22.0f) / 22.0f;
constexpr float  BATT_CAL     = 1.00f;   // tweak until the UI matches a multimeter
constexpr uint8_t BATT_CELLS  = 3;
constexpr float  CELL_LOW_V   = 3.40f;   // warn
constexpr float  CELL_CRIT_V  = 3.20f;   // motors and probe disabled

constexpr int8_t PIN_US_TRIG  = 2;   // HC-SR04 (optional, same pins as your old sketch).
constexpr int8_t PIN_US_ECHO  = 4;   // ECHO is 5 V: use a 1k/2k divider into GPIO4.
constexpr uint16_t OBSTACLE_STOP_CM = 25;

constexpr uint8_t PIN_I2C_SDA  = 21;   // MPU-6500 + BMP280
constexpr uint8_t PIN_I2C_SCL  = 22;
constexpr uint8_t PIN_I2C2_SDA = 19;   // your old BMP280 wiring; checked if it isn't on 21/22
constexpr uint8_t PIN_I2C2_SCL = 18;
constexpr float   TILT_WARN_DEG = 25.0f;

// Free for later: GPIO39 (analog pH), GPIO13/23/15 (RS485 soil pH/NPK sensor RX/TX/DE)
