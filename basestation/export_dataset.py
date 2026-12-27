"""Copy every labelled rover photo into dataset/<label>/ for training.

    python export_dataset.py            # writes basestation/dataset/

The folder layout (one sub-folder per class) is what Hugging Face
`imagefolder`, timm, and `yolo classify train` all expect. See README,
"Making the model work on your crops".
"""

import json
import re
import shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent
CAPTURES = HERE / "data" / "captures"
OUT = HERE / "dataset"

counts: dict[str, int] = {}
for meta in sorted(CAPTURES.glob("*.json")):
    label = json.loads(meta.read_text()).get("label")
    photo = meta.with_suffix(".jpg")
    if not label or not photo.exists():
        continue
    folder = re.sub(r"[^a-z0-9]+", "_", label.lower()).strip("_")
    (OUT / folder).mkdir(parents=True, exist_ok=True)
    shutil.copy2(photo, OUT / folder / photo.name)
    counts[folder] = counts.get(folder, 0) + 1

for name, n in sorted(counts.items()):
    print(f"{n:5d}  {name}")
print(f"{sum(counts.values())} labelled photos in {OUT}" if counts else "No labelled photos yet.")
