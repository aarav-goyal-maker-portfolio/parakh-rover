#pragma once
// Calibration and preferences changed from the web UI, kept in flash (NVS)
// so they survive power cycles and re-uploads.
#include <Preferences.h>
#include "config.h"

struct Settings {
  uint8_t maxPower   = DEFAULT_MAX_POWER_PCT;
  bool    invertL    = DEFAULT_INVERT_LEFT;
  bool    invertR    = DEFAULT_INVERT_RIGHT;
  bool    swapSides  = false;
  bool    obstacleStop = true;
  uint8_t probeUp    = DEFAULT_PROBE_UP_DEG;
  uint8_t probeDown  = DEFAULT_PROBE_DOWN_DEG;
  int8_t  trimB      = 0;      // degrees added to servo B so it meshes with A
  bool    probeCal   = false;  // true once UP/DOWN were set from the UI
  uint16_t soilDry   = 4095;   // raw ADC with the probe in dry air
  uint16_t soilWet   = 1500;   // raw ADC with the probe in a glass of water
  float   mqR0       = 0;      // kΩ; 0 = not calibrated yet
  float   roll0      = 0;      // IMU "level" offsets
  float   pitch0     = 0;

  void load() {
    Preferences p;
    p.begin("rover", true);
    maxPower  = p.getUChar("maxpwr", maxPower);
    invertL   = p.getBool("invl", invertL);
    invertR   = p.getBool("invr", invertR);
    swapSides = p.getBool("swap", swapSides);
    obstacleStop = p.getBool("obst", obstacleStop);
    probeUp   = p.getUChar("pup", probeUp);
    probeDown = p.getUChar("pdown", probeDown);
    trimB     = p.getChar("ptrim", trimB);
    probeCal  = p.getBool("pcal", probeCal);
    soilDry   = p.getUShort("sdry", soilDry);
    soilWet   = p.getUShort("swet", soilWet);
    mqR0      = p.getFloat("mqr0", mqR0);
    roll0     = p.getFloat("roll0", roll0);
    pitch0    = p.getFloat("pitch0", pitch0);
    p.end();
    maxPower = constrain(maxPower, 10, MAX_POWER_LIMIT_PCT);
  }

  void save() const {
    Preferences p;
    p.begin("rover", false);
    p.putUChar("maxpwr", maxPower);
    p.putBool("invl", invertL);
    p.putBool("invr", invertR);
    p.putBool("swap", swapSides);
    p.putBool("obst", obstacleStop);
    p.putUChar("pup", probeUp);
    p.putUChar("pdown", probeDown);
    p.putChar("ptrim", trimB);
    p.putBool("pcal", probeCal);
    p.putUShort("sdry", soilDry);
    p.putUShort("swet", soilWet);
    p.putFloat("mqr0", mqR0);
    p.putFloat("roll0", roll0);
    p.putFloat("pitch0", pitch0);
    p.end();
  }
};

extern Settings cfg;
