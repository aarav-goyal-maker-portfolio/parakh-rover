"""Optional second opinion from Claude's vision model.

Off unless app.py is started with --second-opinion. Credentials come from
ANTHROPIC_API_KEY (or a profile from `ant auth login`). Roughly a few US cents
per photo. Unlike the local model it copes with whole-plant field photos and
crops PlantVillage never covered.
"""

from __future__ import annotations

import base64
import io
import json

from PIL import Image

MODEL = "claude-opus-5-5"

SCHEMA = {
    "type": "object",
    "properties": {
        "plant_visible": {"type": "boolean"},
        "crop": {"type": "string"},
        "healthy": {"type": "boolean"},
        "condition": {"type": "string"},
        "confidence": {"type": "string", "enum": ["low", "medium", "high"]},
        "visible_symptoms": {"type": "array", "items": {"type": "string"}},
        "advice": {"type": "string"},
        "retake_tip": {"type": "string"},
    },
    "required": ["plant_visible", "crop", "healthy", "condition", "confidence",
                 "visible_symptoms", "advice", "retake_tip"],
    "additionalProperties": False,
}

SYSTEM = """You are a plant-health assistant for a student-built farm rover. You get one photo
from the rover's mast camera (a small ESP32 camera, so expect modest resolution and
sometimes harsh light) and judge the plant in it.

- Name the crop if you can; use "unknown" if you can't tell.
- Decide whether the plant looks healthy. If not, give the most likely cause:
  a named disease, pest damage, nutrient deficiency, water or heat stress, or sunscald.
  Field crops in hot climates often show abiotic stress, so consider it.
- List only symptoms you can actually see.
- Be honest about uncertainty. Photos alone can't confirm most diseases; say when a
  closer photo, a look at the underside of the leaf, or a lab or extension-service test
  is needed.
- Advice should be practical, cheap and safe first (remove affected leaves, adjust
  watering, improve airflow) before any chemical treatment.
- If no plant is in view, set plant_visible to false and explain in retake_tip.
Keep every string short: one or two sentences."""


def installed() -> bool:
    try:
        import anthropic  # noqa: F401
    except ImportError:
        return False
    return True


def ask(image: Image.Image, location: str = "") -> dict:
    import anthropic

    im = image.convert("RGB")
    im.thumbnail((1280, 1280))  # ~1,600 image tokens: plenty for leaf detail
    buf = io.BytesIO()
    im.save(buf, "JPEG", quality=90)
    data = base64.standard_b64encode(buf.getvalue()).decode("ascii")

    prompt = "What is the health of the plant in this photo?"
    if location:
        prompt += f" The rover is working in {location}."

    client = anthropic.Anthropic()
    try:
        response = client.beta.messages.create(
            model=MODEL,
            max_tokens=16000,
            # If a safety classifier declines, retry on Anthropic's recommended fallback model.
            betas=["server-side-fallback-2026-07-01"],
            fallbacks="default",
            output_config={"effort": "medium",
                           "format": {"type": "json_schema", "schema": SCHEMA}},
            system=SYSTEM,
            messages=[{
                "role": "user",
                "content": [
                    {"type": "image", "source": {"type": "base64", "media_type": "image/jpeg", "data": data}},
                    {"type": "text", "text": prompt},
                ],
            }],
        )
    except anthropic.AuthenticationError:
        return {"error": "Anthropic API key not accepted"}
    except anthropic.RateLimitError:
        return {"error": "Rate limited by the Anthropic API — try again in a minute"}
    except anthropic.APIStatusError as e:
        return {"error": f"Anthropic API error {e.status_code}: {e.message}"}
    except anthropic.APIConnectionError:
        return {"error": "No internet connection for the second opinion"}

    if response.stop_reason == "refusal":
        return {"error": "The model declined to answer this image"}
    text = next((b.text for b in response.content if b.type == "text"), "")
    try:
        result = json.loads(text)
    except json.JSONDecodeError:
        return {"error": f"Unexpected reply (stop reason: {response.stop_reason})"}

    if not result["plant_visible"]:
        summary = f"No plant in view. {result['retake_tip']}"
    elif result["healthy"]:
        summary = f"{result['crop']} looks healthy ({result['confidence']} confidence). {result['advice']}"
    else:
        summary = (f"{result['crop']}: {result['condition']} ({result['confidence']} confidence). "
                   f"{result['advice']}")
    result["summary"] = summary
    result["model"] = response.model
    return result
