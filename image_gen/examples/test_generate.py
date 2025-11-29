# test_generate.py
import os
import base64
import json
import requests

BASE_URL = "http://localhost:8000"  # поменяй, если сервис висит не локально
OUT_DIR = "./out_generate"

def main():
    os.makedirs(OUT_DIR, exist_ok=True)

    payload = {
        "prompts": [
            "катапульта любви",
            "мамонт",
            "дикий шершень"
        ],
        "num_images_per_prompt": 1,
        "negative_prompt": "злой дурундундун",
        "width": 512,
        "height": 512,
        "num_inference_steps": 40,
        "true_cfg_scale": 4,
        "seed": 0,
        "output_format": "base64",
        "return_metadata": True
    }

    url = f"{BASE_URL}/generate"
    resp = requests.post(url, json=payload)
    resp.raise_for_status()

    data = resp.json()
    # предполагаем, что сервер возвращает поле "images": List[str]
    images_b64 = data.get("images") or data.get("result") or []

    if not images_b64:
        raise RuntimeError(f"В ответе нет картинок, пришло: {json.dumps(data, ensure_ascii=False, indent=2)}")

    for idx, img_b64 in enumerate(images_b64):
        img_bytes = base64.b64decode(img_b64)
        out_path = os.path.join(OUT_DIR, f"generate_{idx:03d}.png")
        with open(out_path, "wb") as f:
            f.write(img_bytes)
        print(f"Сохранил {out_path}")

if __name__ == "__main__":
    main()
