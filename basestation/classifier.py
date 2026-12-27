"""Leaf-disease classifier that runs on the laptop CPU with onnxruntime.

Both bundled models were trained on PlantVillage (38 classes, 14 crops: apple,
blueberry, cherry, corn, grape, orange, peach, bell pepper, potato, raspberry,
soybean, squash, strawberry, tomato). PlantVillage photos are single leaves on
plain backgrounds, so on real field photos expect roughly 25-40 % top-1
accuracy (PlantDoc benchmark). Treat results as a hint, and see the README for
how to fine-tune on your own rover photos.
"""

from __future__ import annotations

import json
import time
from dataclasses import dataclass

import numpy as np
import onnxruntime as ort
from huggingface_hub import hf_hub_download
from PIL import Image

IMAGENET_MEAN = [0.485, 0.456, 0.406]
IMAGENET_STD = [0.229, 0.224, 0.225]

# Revisions are pinned so a later upload to the repo can't silently change results.
MODELS = {
    "dinov2": {
        "title": "DINOv2-small, PlantVillage (CC-BY-SA-4.0)",
        "repo": "rodynaemad/plant-disease-dinov2-small",
        "revision": "06ebf5e308e100fd000d738c42b059ebb5f58a16",
        "file": "onnx/model_with_features_quantized.onnx",  # 24 MB, ~45 ms
        "mean": IMAGENET_MEAN,
        "std": IMAGENET_STD,
    },
    "mobilenet": {
        "title": "MobileNetV2, PlantVillage",
        "repo": "onnx-community/mobilenet_v2_1.0_224-plant-disease-identification-ONNX",
        "revision": "95110a1ffcc188d1b5a36524d52e303e40c2403d",
        "file": "onnx/model.onnx",  # 9 MB, ~6 ms (avoid the int8 file: much less accurate)
        "mean": [0.5, 0.5, 0.5],
        "std": [0.5, 0.5, 0.5],
    },
}

# The 38 PlantVillage classes, in the order both models use: (crop, condition).
PLANTVILLAGE = [
    ("Apple", "Apple scab"), ("Apple", "Black rot"), ("Apple", "Cedar apple rust"), ("Apple", "healthy"),
    ("Blueberry", "healthy"), ("Cherry", "Powdery mildew"), ("Cherry", "healthy"),
    ("Corn", "Cercospora / gray leaf spot"), ("Corn", "Common rust"), ("Corn", "Northern leaf blight"),
    ("Corn", "healthy"), ("Grape", "Black rot"), ("Grape", "Esca (black measles)"),
    ("Grape", "Leaf blight (Isariopsis)"), ("Grape", "healthy"), ("Orange", "Citrus greening (HLB)"),
    ("Peach", "Bacterial spot"), ("Peach", "healthy"), ("Bell pepper", "Bacterial spot"),
    ("Bell pepper", "healthy"), ("Potato", "Early blight"), ("Potato", "Late blight"), ("Potato", "healthy"),
    ("Raspberry", "healthy"), ("Soybean", "healthy"), ("Squash", "Powdery mildew"),
    ("Strawberry", "Leaf scorch"), ("Strawberry", "healthy"), ("Tomato", "Bacterial spot"),
    ("Tomato", "Early blight"), ("Tomato", "Late blight"), ("Tomato", "Leaf mold"),
    ("Tomato", "Septoria leaf spot"), ("Tomato", "Spider mites"), ("Tomato", "Target spot"),
    ("Tomato", "Yellow leaf curl virus"), ("Tomato", "Mosaic virus"), ("Tomato", "healthy"),
]

LOW_CONFIDENCE = 0.40


@dataclass
class Prediction:
    crop: str
    condition: str
    score: float

    @property
    def healthy(self) -> bool:
        return self.condition == "healthy"

    @property
    def label(self) -> str:
        return f"{self.crop} — {self.condition}"


class CropClassifier:
    def __init__(self, name: str = "dinov2"):
        spec = MODELS[name]
        self.name = name
        self.title = spec["title"]
        path = hf_hub_download(spec["repo"], spec["file"], revision=spec["revision"])
        config = hf_hub_download(spec["repo"], "config.json", revision=spec["revision"])
        id2label = json.load(open(config))["id2label"]
        if len(id2label) == len(PLANTVILLAGE):
            self.classes = PLANTVILLAGE
        else:  # some other model: fall back to its raw labels
            self.classes = [(id2label[str(i)], "") for i in range(len(id2label))]
        self.session = ort.InferenceSession(path, providers=["CPUExecutionProvider"])
        self.input_name = self.session.get_inputs()[0].name
        outputs = [o.name for o in self.session.get_outputs()]
        self.logits_index = outputs.index("logits") if "logits" in outputs else 0
        self.mean = np.array(spec["mean"], dtype=np.float32)
        self.std = np.array(spec["std"], dtype=np.float32)

    def _tensor(self, im: Image.Image) -> np.ndarray:
        # Same as the models' preprocessor: short side to 256 (bicubic), centre crop 224.
        w, h = im.size
        s = 256 / min(w, h)
        im = im.resize((max(224, round(w * s)), max(224, round(h * s))), Image.BICUBIC)
        w, h = im.size
        left, top = (w - 224) // 2, (h - 224) // 2
        im = im.crop((left, top, left + 224, top + 224))
        x = (np.asarray(im, dtype=np.float32) / 255.0 - self.mean) / self.std
        return x.transpose(2, 0, 1)

    def _probs(self, views: list[Image.Image]) -> np.ndarray:
        probs = []
        for v in views:  # one at a time: not every exported model has a dynamic batch axis
            x = self._tensor(v)[None].astype(np.float32)
            logits = self.session.run(None, {self.input_name: x})[self.logits_index][0]
            p = np.exp(logits - logits.max())
            probs.append(p / p.sum())
        return np.array(probs)

    def predict(self, im: Image.Image, tiles: bool = True) -> dict:
        """Classify the whole frame plus (optionally) its four quarters.

        The mast camera usually sees several leaves; a quarter that looks
        diseased is reported as a hotspot even if the whole frame looks fine.
        """
        t0 = time.perf_counter()
        im = im.convert("RGB")
        views, names = [im], ["whole frame"]
        if tiles:
            w, h = im.size
            for name, box in [("top-left", (0, 0, w // 2, h // 2)), ("top-right", (w // 2, 0, w, h // 2)),
                              ("bottom-left", (0, h // 2, w // 2, h)), ("bottom-right", (w // 2, h // 2, w, h))]:
                views.append(im.crop(box))
                names.append(name)
        probs = self._probs(views)
        overall = probs.mean(axis=0)
        order = np.argsort(-overall)[:3]
        top = [Prediction(*self.classes[i], float(overall[i])) for i in order]

        hotspot = None
        diseased = [i for i, (_, cond) in enumerate(self.classes) if cond not in ("healthy", "")]
        if diseased and len(views) > 1:
            v, c = max(((v, c) for v in range(1, len(views)) for c in diseased), key=lambda vc: probs[vc[0], vc[1]])
            if probs[v, c] >= 0.6 and self.classes[c] != (top[0].crop, top[0].condition):
                hotspot = {"where": names[v], "label": Prediction(*self.classes[c], float(probs[v, c])).label,
                           "score": float(probs[v, c])}

        best = top[0]
        if best.score < LOW_CONFIDENCE:
            summary = "Not sure — no clear match"
            note = ("Low confidence. Get the camera closer so one leaf fills most of the frame, "
                    "in even light. This model only knows 14 crops (see README).")
        elif best.healthy:
            summary = f"Looks healthy: {best.crop} ({best.score:.0%})"
            note = "No disease pattern the model knows about."
        else:
            summary = f"{best.crop}: {best.condition} ({best.score:.0%})"
            note = "Possible disease — check the plant by eye before treating anything."
        if hotspot:
            note += f" Also check the {hotspot['where']} of the photo: looks like {hotspot['label']} ({hotspot['score']:.0%})."

        return {
            "summary": summary,
            "note": note,
            "crop": best.crop,
            "condition": best.condition,
            "healthy": best.healthy if best.score >= LOW_CONFIDENCE else None,
            "confidence": best.score,
            "top": [{"label": p.label, "score": p.score} for p in top],
            "hotspot": hotspot,
            "model": self.title,
            "ms": round((time.perf_counter() - t0) * 1000),
        }
