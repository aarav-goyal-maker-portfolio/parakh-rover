"""Parakh Rover base station: run this on the laptop that drives the rover.

    python app.py                                   # laptop on the rover's hotspot
    python app.py --rover http://parakh-rover.local # rover and laptop on the same WiFi
    python app.py --second-opinion --location "Dubai, UAE"   # also ask Claude (needs an API key)

What it does
  * /api/diagnose  grabs a full-resolution photo from the rover's camera, runs the
                   leaf-disease model, and saves the photo + result in data/captures/
  * logs rover telemetry and every soil sample to CSV files in data/
  * dashboard at http://localhost:8000: diagnosis history, labelling, soil log, downloads

The rover's control page calls /api/diagnose when you press "Diagnose crop":
put the address printed at startup into the page's Settings > AI base station.
"""

from __future__ import annotations

import argparse
import csv
import io
import json
import socket
import threading
import time
from datetime import datetime
from pathlib import Path

import requests
from flask import Flask, jsonify, request, send_from_directory
from PIL import Image

import second_opinion
from classifier import MODELS, PLANTVILLAGE, CropClassifier

HERE = Path(__file__).resolve().parent
DATA = HERE / "data"
CAPTURES = DATA / "captures"

app = Flask(__name__)
lock = threading.Lock()
state = {"rover": None, "seen": 0.0}
classifier: CropClassifier
args: argparse.Namespace


# ———————————————— helpers ————————————————
def append_csv(name: str, row: dict) -> None:
    path = DATA / name
    with lock:
        new = not path.exists()
        with path.open("a", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=list(row))
            if new:
                writer.writeheader()
            writer.writerow(row)


def rover_status() -> dict | None:
    with lock:
        if state["rover"] and time.time() - state["seen"] < 10:
            return state["rover"]
    return None


def camera_from_rover() -> str | None:
    st = rover_status()
    cam = (st or {}).get("cam") or {}
    if cam.get("ip") and cam.get("age", 9999) < 60:
        return f"http://{cam['ip']}"
    return None


def g(d: dict | None, *path, default=None):
    """Nested get that tolerates missing/null sections (sensors not fitted)."""
    for key in path:
        if not isinstance(d, dict):
            return default
        d = d.get(key)
    return default if d is None else d


@app.after_request
def cors(resp):
    # The rover's page (http://192.168.4.1) calls us from another origin.
    resp.headers["Access-Control-Allow-Origin"] = "*"
    resp.headers["Access-Control-Allow-Methods"] = "GET, POST, OPTIONS"
    resp.headers["Access-Control-Allow-Headers"] = "Content-Type"
    resp.headers["Access-Control-Allow-Private-Network"] = "true"
    return resp


# ———————————————— crop diagnosis ————————————————
@app.route("/api/diagnose", methods=["POST", "OPTIONS"])
def diagnose():
    if request.method == "OPTIONS":
        return "", 204
    upload = request.files.get("image")
    if upload:
        raw, source = upload.read(), "upload"
    else:
        cam = request.args.get("cam") or camera_from_rover()
        if not cam:
            return jsonify(error="No camera address — is the camera powered and registered with the rover?"), 400
        cam = (cam if cam.startswith("http") else f"http://{cam}").rstrip("/")
        try:
            r = requests.get(f"{cam}/capture", params={"size": args.capture_size}, timeout=15)
            r.raise_for_status()
        except requests.RequestException as e:
            return jsonify(error=f"Couldn't get a photo from {cam} ({e.__class__.__name__})"), 502
        raw, source = r.content, cam
    try:
        image = Image.open(io.BytesIO(raw))
        image.load()
    except Exception:
        return jsonify(error="That wasn't an image the base station could read"), 400

    now = datetime.now()
    stamp = now.strftime("%Y%m%d-%H%M%S-%f")[:-3]
    CAPTURES.mkdir(parents=True, exist_ok=True)
    (CAPTURES / f"{stamp}.jpg").write_bytes(raw)

    result = classifier.predict(image)
    result.update(id=stamp, image=f"/captures/{stamp}.jpg", time=now.isoformat(timespec="seconds"),
                  source=source, label=None)
    if args.second_opinion and request.args.get("second", "1") != "0":
        so = second_opinion.ask(image, args.location)
        if "error" in so:
            so["summary"] = f"Second opinion unavailable: {so['error']}"
        result["second_opinion"] = so
    else:
        result["second_opinion"] = None

    st = rover_status()
    result["rover"] = {
        "soil_pct": g(st, "soil", "pct"), "temp_c": g(st, "env", "t"),
        "air_ppm": g(st, "air", "ppm"), "battery_v": g(st, "bat", "v"),
    }
    (CAPTURES / f"{stamp}.json").write_text(json.dumps(result, indent=2))
    so = result["second_opinion"] or {}
    append_csv("diagnoses.csv", {
        "time": result["time"], "id": stamp, "crop": result["crop"], "condition": result["condition"],
        "confidence": round(result["confidence"], 3), "healthy": result["healthy"],
        "hotspot": (result["hotspot"] or {}).get("label", ""), "model": result["model"],
        "second_crop": so.get("crop", ""), "second_condition": so.get("condition", ""),
        "second_confidence": so.get("confidence", ""), "soil_pct": result["rover"]["soil_pct"],
        "temp_c": result["rover"]["temp_c"],
    })
    print(f"[diagnose] {stamp}: {result['summary']}")
    return jsonify(result)


@app.get("/api/history")
def history():
    n = int(request.args.get("n", 40))
    files = sorted(CAPTURES.glob("*.json"), reverse=True)[:n] if CAPTURES.exists() else []
    return jsonify([json.loads(f.read_text()) for f in files])


@app.post("/api/label")
def label():
    """Record what the plant in a photo really was — this becomes your training set."""
    body = request.get_json(force=True, silent=True) or {}
    stamp, value = str(body.get("id", "")), str(body.get("label", "")).strip()
    path = CAPTURES / f"{stamp}.json"
    if not stamp or "/" in stamp or not path.exists():
        return jsonify(error="unknown photo id"), 404
    result = json.loads(path.read_text())
    result["label"] = value or None
    path.write_text(json.dumps(result, indent=2))
    append_csv("labels.csv", {"time": datetime.now().isoformat(timespec="seconds"), "id": stamp, "label": value})
    return jsonify(ok=True)


@app.get("/api/classes")
def classes():
    names = sorted({f"{crop} — {cond}" for crop, cond in PLANTVILLAGE})
    return jsonify(names)


# ———————————————— rover log ————————————————
@app.get("/api/rover")
def rover():
    st = rover_status()
    return jsonify(ok=st is not None, status=st, url=args.rover)


@app.get("/api/soil")
def soil():
    path = DATA / "soil_samples.csv"
    if not path.exists():
        return jsonify([])
    with lock, path.open() as f:
        rows = list(csv.DictReader(f))
    return jsonify(rows[-50:][::-1])


@app.get("/api/health")
def health():
    return jsonify(ok=True, model=classifier.title, second_opinion=args.second_opinion)


@app.get("/captures/<path:name>")
def capture_file(name):
    return send_from_directory(CAPTURES, name)


@app.get("/data/<name>")
def data_file(name):
    if not name.endswith(".csv"):
        return "not found", 404
    return send_from_directory(DATA, name, as_attachment=True)


@app.get("/")
def dashboard():
    return send_from_directory(HERE, "dashboard.html")


def telemetry_row(st: dict) -> dict:
    return {
        "time": datetime.now().isoformat(timespec="seconds"), "rover_up_s": g(st, "up"),
        "battery_v": g(st, "bat", "v"), "battery_pct": g(st, "bat", "pct"),
        "soil_last_id": g(st, "soil", "id"), "soil_last_pct": g(st, "soil", "pct"),
        "air_v": g(st, "air", "v"), "air_ppm": g(st, "air", "ppm"),
        "temp_c": g(st, "env", "t"), "pressure_hpa": g(st, "env", "p"),
        "tilt_deg": g(st, "imu", "tilt"), "distance_cm": g(st, "dist"),
        "drive_l": g(st, "drv", "l"), "drive_r": g(st, "drv", "r"),
        "probe": g(st, "prb", "st"), "wifi_rssi": g(st, "net", "rssi"), "last_reset": g(st, "rst"),
    }


def poll_rover() -> None:
    """Every 2 s: refresh rover status; log telemetry; log new soil samples once each."""
    marker = DATA / ".soil_state.json"
    saved = json.loads(marker.read_text()) if marker.exists() else {"boot": 0, "last_id": 0}
    last_log = 0.0
    while True:
        try:
            st = requests.get(f"{args.rover}/api/status", timeout=3).json()
            now = time.time()
            with lock:
                state.update(rover=st, seen=now)
            if now - last_log >= args.log_every:
                last_log = now
                append_csv("telemetry.csv", telemetry_row(st))

            # Sample ids restart at 1 whenever the rover reboots, so track its boot time.
            boot = now - st.get("up", 0)
            if abs(boot - saved["boot"]) > 30:
                saved = {"boot": boot, "last_id": 0}
            if g(st, "soil", "id", default=0) > saved["last_id"]:
                samples = requests.get(f"{args.rover}/api/samples", timeout=3).json()
                for s in sorted(samples, key=lambda s: s["id"]):
                    if s["id"] <= saved["last_id"]:
                        continue
                    taken = datetime.fromtimestamp(boot + s["up"]).isoformat(timespec="seconds")
                    append_csv("soil_samples.csv", {"time": taken, "sample": s["id"], "moisture_pct": s["pct"],
                                                    "raw": s["raw"], "air_temp_c": s["temp"], "air_ppm": s["ppm"]})
                    print(f"[soil] sample {s['id']}: {s['pct']}% moisture (raw {s['raw']})")
                    saved["last_id"] = s["id"]
                marker.write_text(json.dumps(saved))
        except (requests.RequestException, ValueError, KeyError, TypeError):
            pass
        time.sleep(2)


def lan_addresses() -> list[str]:
    ips = set()
    for probe in ("192.168.4.1", "8.8.8.8"):
        try:
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
                s.connect((probe, 80))
                ips.add(s.getsockname()[0])
        except OSError:
            pass
    return sorted(ip for ip in ips if not ip.startswith("127."))


def main() -> None:
    global args, classifier
    p = argparse.ArgumentParser(description="Parakh Rover base station")
    p.add_argument("--rover", default="http://192.168.4.1", help="rover address (default: its own hotspot)")
    p.add_argument("--port", type=int, default=8000)
    p.add_argument("--model", choices=sorted(MODELS), default="dinov2")
    p.add_argument("--capture-size", default="uxga", choices=["vga", "svga", "xga", "hd", "sxga", "uxga"])
    p.add_argument("--second-opinion", action="store_true",
                   help="also ask Claude about each photo (needs ANTHROPIC_API_KEY; a few US cents per photo)")
    p.add_argument("--location", default="", help='e.g. "Dubai, UAE" — helps the second opinion')
    p.add_argument("--log-every", type=float, default=10, help="seconds between telemetry rows")
    args = p.parse_args()
    args.rover = args.rover.rstrip("/")
    if args.second_opinion and not second_opinion.installed():
        p.error("--second-opinion needs the anthropic package: pip install anthropic")

    DATA.mkdir(exist_ok=True)
    print(f"Loading model '{args.model}' (first run downloads it)…")
    classifier = CropClassifier(args.model)
    threading.Thread(target=poll_rover, daemon=True).start()

    print("\nParakh base station ready")
    print(f"  dashboard:       http://localhost:{args.port}")
    for ip in lan_addresses():
        print(f"  rover Settings:  AI base station = http://{ip}:{args.port}")
    print(f"  rover:           {args.rover}")
    print(f"  second opinion:  {'on (' + second_opinion.MODEL + ')' if args.second_opinion else 'off'}\n")
    app.run(host="0.0.0.0", port=args.port, threaded=True)


if __name__ == "__main__":
    main()
