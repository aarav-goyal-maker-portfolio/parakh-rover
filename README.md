# Parakh — Autonomous Agricultural Rover for Soil Sensing & Crop-Disease Detection

**Parakh** is a 6-wheel passive rocker-bogie agricultural rover built to bring low-cost, field-level soil diagnostics and crop-disease screening to smallholder farmers, developed in collaboration with **Punjab Agricultural University (PAU), Ludhiana** (trials across **300 farms in Punjab**).

> **Intellectual Property:** Provisional patent applications filed October 2026 in **India (No. 202611126329)** and the **United States (No. 64/186,836)** — *Agricultural Rover with Rocker-Bogie Suspension, Soil Probe and Crop-Disease Camera*.

---

## System Architecture

```text
┌────────────────────────────────────────────────────────────────────────────┐
│                              PARAKH ROVER                                  │
│  6-Wheel Equal-Load Rocker-Bogie + Low Rear Differential Linkage           │
│                                                                            │
│  [ESP32 DevKit V1] ──┬── 2× L298N Dual H-Bridge ──▶ 6× DC Gear Motors      │
│   Web UI / WebSocket │── 2× Opposed Servos ──▶ Twin-Pinion Hollow Rack     │
│   + OTA Firmware     │                         └─ Soil Moisture & pH Probe │
│                      │── I2C: MPU-6500 IMU (tilt interlock) + BMP280       │
│                      │── Analog: MQ-135 Air Quality, Battery Sense Divider │
│                      └── HC-SR04 Ultrasonic Obstacle Sensor                │
│                                                                            │
│  [ESP32-CAM / ESP32-S3 Mast Head] ── Wi-Fi MJPEG & Full-Res Stills ───────┐│
└───────────────────────────────────────────────────────────────────────────│┘
                                                                            ▼
                                                ┌────────────────────────────┐
                                                │   Farmer's Smartphone      │
                                                │   (On-Phone DINOv2 Model)  │
                                                │  • Runs directly on phone  │
                                                │    (no laptop needed in    │
                                                │     rural India)           │
                                                │  • Offloads full-res vision│
                                                │    the ESP32 can't run     │
                                                │  • Soil + diagnosis record │
                                                └────────────────────────────┘
```

Because rural farmers in India typically only have smartphones—not laptops—and the rover's ESP32 microcontroller cannot run full-resolution vision models on-chip, Parakh sends full-resolution crop photographs over local Wi-Fi straight to a **DINOv2 leaf-disease classifier running directly on the farmer's phone**. The `basestation/` directory also includes the Python/ONNX reference inference server, telemetry logger, and dataset-labelling/export tools used to collect and label field photos for fine-tuning during the Punjab trials.

---

## Key Mechanical & Electrical Engineering Decisions

### 1. Equal-Load Rocker-Bogie Kinematics & Low Rear Differential
- **Equal static load sharing:** On each side, the main rocker pivots on the chassis directly above the middle axle ($b = s$) and the bogie pivots midway between the front and middle axles ($a = s/2$). By moment equilibrium ($F_B a = F_R b$, $F_B + F_R = W/2$), every wheel carries exactly $W/6$ on level ground while keeping all six wheels planted over furrows and clods without springs.
- **Low rear differential bar:** Coupling the left and right rockers via a transverse bar and drop links at the rear halves single-side pitch disturbances at the chassis (steadying the mast camera and soil probe) while leaving the top deck completely clear.

### 2. Twin-Pinion Hollow Double-Sided Rack Soil Probe
- Two opposed servos turn pinions in opposite directions on both faces of a vertical double-sided rack: lateral tooth forces cancel (self-centering the rack without extra linear rails) while vertical insertion forces add.
- The rack is hollow so the probe cable routes internally up to the electronics bay and cannot be pinched by the gears. An IMU tilt check verifies chassis angle before deployment; probe excitation power is switched on GPIO5 only during sampling to prevent electrode corrosion.

### 3. Power-Rail Redesign (Solving Motor-Start Brownouts)
- **Failure in Prototype v1:** Routing 3S 18650 motor current through 26 AWG Dupont jumpers and a breadboard rail caused voltage sag and ground bounce whenever all six motors started simultaneously, tripping the ESP32 brownout detector. In addition, the MQ-135 originally shared GPIO14 (an ADC2 pin incompatible with active Wi-Fi and already assigned to the left motor).
- **Fix in v2:** Dedicated 18 AWG silicone power bus → 5 A inline fuse → XT60 disconnect → star-ground screw terminal; separate **XL4015 5 V / 5 A buck converter** with a 1000 µF rail capacitor powering the ESP32, camera, servos, and sensors independently of the 12 V L298N bus; 0.1 µF ceramic snubbers across motor tabs; hardware resistor dividers for 3.3 V ADC safety (100k/22k battery sense, 10k/20k MQ-135 on GPIO35, 1k/2k HC-SR04 echo).

---

## Repository Structure

| Path | Contents |
|---|---|
| `firmware/parakh_rover/` | ESP32 DevKit V1 firmware — Wi-Fi AP/STA, phone-friendly WebSocket drive & joystick UI (`web_ui.h`), soft-start motor control (`drive.h`), dual-servo probe calibration & interlocks (`probe.h`), IMU/soil/gas/battery telemetry (`sensors.h`), OTA updates |
| `firmware/parakh_cam/` | Mast camera firmware supporting ESP32-CAM (AI-Thinker) and ESP32-S3 camera boards, with automatic GC2145 software-JPEG fallback and multi-viewer streaming |
| `firmware/prebuilt/` | Ready-to-flash `.bin` firmware images |
| `cad/` | Parametric Python CAD generator (`build_parts.py`), fit checker (`check_fit.py`), print-ready `.stl` files, editable `.step` assemblies, and renders |
| `basestation/` | Reference DINOv2 ONNX crop-disease classifier (`classifier.py`), Flask inference/telemetry dashboard (`app.py`, `dashboard.html`), and field dataset labelling/export pipeline (`export_dataset.py`) used for training & PAU trial data curation |
| `Parakh-Rover-Build-Guide.pdf` | 38-page staged assembly, rewiring, calibration, and test manual |
| `Rover photos/` | Build, internal wiring, and field-test photography |

---

## Flashing Firmware & Running the Reference Classifier / Labelling Tool

### Flashing Prebuilt Firmware (ESP32 DevKit V1)
```bash
python3 -m pip install esptool
python3 -m esptool --chip esp32 --port /dev/cu.usbserial-XXXX --baud 460800 \
  write-flash 0x0 firmware/prebuilt/rover-esp32-devkit-v1.bin
```
Connect your phone to Wi-Fi hotspot `Parakh-Rover` (default password `parakh123`) and open `http://192.168.4.1`.

### Reference Classifier & Field Dataset Labelling Dashboard
```bash
cd basestation
python3 -m pip install -r requirements.txt
python3 app.py
# Dashboard opens at http://localhost:8000
```

### Regenerating Parametric CAD
See [`cad/README.md`](cad/README.md) for print orientations (support-free PETG/ASA) and assembly steps.
