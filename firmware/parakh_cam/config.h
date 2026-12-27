#pragma once
/*************************************************
 * Parakh Cam — settings. Pick your board, then match the WiFi to the rover.
 *
 * Arduino IDE board settings:
 *   Freenove / generic ESP32-S3-CAM : Board "ESP32S3 Dev Module", PSRAM "OPI PSRAM",
 *                        Flash Size to match the board (8 MB or 16 MB)
 *   XIAO ESP32S3 Sense : Board "XIAO_ESP32S3", PSRAM "OPI PSRAM"
 *   AI-Thinker ESP32-CAM : Board "AI Thinker ESP32-CAM"
 *************************************************/

// ——— exactly one of these ———
#define CAMERA_MODEL_ESP32S3_EYE       // Freenove ESP32-S3-WROOM CAM and most "ESP32-S3-CAM N16R8" boards
// #define CAMERA_MODEL_XIAO_ESP32S3   // Seeed XIAO ESP32S3 Sense
// #define CAMERA_MODEL_AI_THINKER     // classic AI-Thinker ESP32-CAM

// ——— WiFi ———
// Same values as the rover's config.h. The camera tries STA_SSID first (if set),
// then the rover's own hotspot, and keeps alternating until one works.
#define STA_SSID      ""
#define STA_PASS      ""
#define ROVER_AP_SSID "Parakh-Rover"
#define ROVER_AP_PASS "parakh123"
#define ROVER_HOST    "parakh-rover"   // mDNS name of the rover (used on STA networks)
#define HOSTNAME      "parakh-cam"     // http://parakh-cam.local
#define OTA_PASS      "parakh-ota"     // wireless upload password (same as the rover)

// ——— image ———
#define STREAM_SIZE   FRAMESIZE_VGA    // 640x480 live view: smooth and light on WiFi
#define CAPTURE_SIZE  FRAMESIZE_UXGA   // 1600x1200 stills for crop diagnosis
constexpr int STREAM_QUALITY = 12;     // JPEG 4..63, lower = better
constexpr int MAX_STREAM_FPS = 15;     // leaves WiFi airtime for driving commands
constexpr int MAX_STREAMS    = 3;      // phone + laptop + one spare
// Flip if the picture is upside down / mirrored on your mast mount.
constexpr bool CAM_VFLIP   = false;
constexpr bool CAM_HMIRROR = false;
