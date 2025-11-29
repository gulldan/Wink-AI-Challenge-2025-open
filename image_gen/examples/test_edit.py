# test_edit.py
import os
import base64
import json
import requests

BASE_URL = "http://localhost:8000"  # если сервис не локально, поменяй
OUT_DIR = "./out_edit"

# База: to, что будем редактировать
BASE_IMAGE_PATH = "./out_generate/generate_001.png"
# Референс: влетает как refs
REF_IMAGE_PATH = "./out_generate/generate_002.png"


def main():
    if not os.path.isfile(BASE_IMAGE_PATH):
        raise FileNotFoundError(f"Не нашёл базовый файл: {BASE_IMAGE_PATH}")

    if not os.path.isfile(REF_IMAGE_PATH):
        raise FileNotFoundError(f"Не нашёл референс: {REF_IMAGE_PATH}")

    os.makedirs(OUT_DIR, exist_ok=True)

    url = f"{BASE_URL}/edit"

    # form-data поля (кроме файлов)
    data = {
        "prompt": "add animal from referens to main photo",
        # negative_prompt не указываем — возьмётся дефолт из конфига
        "num_images": 1,
        "num_inference_steps": 40,
        "true_cfg_scale": 4,
        "seed": 0,
        "output_format": "base64",
    }

    # multipart/form-data: 1 фото + 1 реф
    with open(BASE_IMAGE_PATH, "rb") as base_f, open(REF_IMAGE_PATH, "rb") as ref_f:
        files = [
            ("photo", ("generate_001.png", base_f, "image/png")),
            ("refs", ("generate_002.png", ref_f, "image/png")),
        ]

        resp = requests.post(url, data=data, files=files)
        resp.raise_for_status()

    data_resp = resp.json()
    # подстройка на случай если поле названо иначе
    images_b64 = data_resp.get("images") or data_resp.get("result") or []

    if not images_b64:
        raise RuntimeError(
            "В ответе нет картинок, вот что пришло:\n"
            + json.dumps(data_resp, ensure_ascii=False, indent=2)
        )

    for idx, img_b64 in enumerate(images_b64):
        img_bytes = base64.b64decode(img_b64)
        out_path = os.path.join(OUT_DIR, f"edit_{idx:03d}.png")
        with open(out_path, "wb") as f:
            f.write(img_bytes)
        print(f"Сохранил {out_path}")


if __name__ == "__main__":
    main()
