"""Predefined style prompts for image generation."""
import json
from typing import Dict

# Дефолтный стиль качества для промптов без указанного стиля
DEFAULT_QUALITY_STYLE = (
    "4k uhd aesthetic, cinema-grade image, ultra detailed, high dynamic range (hdr10), "
    "rich p3-d65 color, aces-like tonemapping, natural skin tones, fine micro-contrast, "
    "soft film grain, shallow depth of field, creamy bokeh, volumetric light, global illumination"
)

STYLES: Dict[str, Dict[str, str]] = {
    # --- базовые 5 ---
    "anime_cyberpunk_neon": {
        "label": "Неон-аниме киберпанк",
        "prompt": "anime cyberpunk, neon city at night, rain, strong rim light, cinematic lighting",
    },
    "film_noir": {
        "label": "Фильм-нуар / нео-нуар",
        "prompt": "film noir, high contrast black and white, dramatic shadows, cigarette smoke, venetian blinds, 35mm film grain",
    },
    "vaporwave_synthwave": {
        "label": "Вейпорвейв / синтвейв ретро",
        "prompt": "vaporwave synthwave, 80s retro, vhs artifacts, pink blue gradient, grid floor, palm trees, retro computer UI",
    },
    "manga_halftone": {
        "label": "Комикс / манга с растром",
        "prompt": "manga comic style, black and white, halftone screen tones, bold lines, speed lines, panel composition",
    },
    "doc_handheld": {
        "label": "Грязный документальный реализм / handheld",
        "prompt": "cinematic documentary style, handheld camera, natural light, slight motion blur, subtle film grain, dutch angle",
    },
    # --- удивительные 5 ---
    "liminal_backrooms": {
        "label": "Liminal Backrooms office horror",
        "prompt": "liminal space, empty office corridor, mono-yellow walls, fluorescent lights, no people, eerie surreal horror, wide angle",
    },
    "analog_vhs_horror": {
        "label": "VHS analog horror kids show gone wrong",
        "prompt": "analog horror, 90s vhs tv show, mascot costume, low-fidelity video, tracking noise, static, corrupted frames, eerie subtitles",
    },
    "soviet_retrofuturism": {
        "label": "Советский ретрофутуризм / космическая пропаганда",
        "prompt": "Soviet retrofuturism propaganda poster, heroic cosmonauts, bold geometry, red and orange palette, strong typography, grainy print",
    },
    "medieval_marginalia_surreal": {
        "label": "Medieval marginalia fever dream",
        "prompt": "medieval manuscript marginalia, illuminated manuscript style, knights fighting snails, grotesque hybrids, gold leaf, parchment texture",
    },
    "glitch_datamosh": {
        "label": "Glitch / datamosh reality break",
        "prompt": "datamosh glitch art, broken video compression, smeared motion vectors, fragmented faces, corrupted frames, intense digital artifacts",
    },
    # --- самые конченные и уникальные 5 ---
    "ar_debug_hud": {
        "label": "AR dev-build с дебаг-HUD",
        "prompt": "AR dev build debug HUD, bounding boxes, segmentation masks, on-screen FPS counters, telemetry overlays, wireframe, developer watermark",
    },
    "soviet_blueprint_gost": {
        "label": "Техчертёж по ГОСТ (изометрия)",
        "prompt": "technical blueprint GOST style, cyan blueprint paper, white linework, isometric cutaway, cyrillic annotations, dimension arrows, cross-hatching",
    },
    "thermal_noir": {
        "label": "Thermal-Noir (FLIR детектив)",
        "prompt": "thermal imaging palette, high-contrast heat signatures, rainy night, long-lens surveillance, detective mood, 8-bit thermal noise",
    },
    "claymation_bts": {
        "label": "Клеймейшн со следами рук (BTS)",
        "prompt": "stop-motion claymation, visible fingerprints, wire armature rigs, slightly imperfect frames, soft practical lighting, behind-the-scenes vibe",
    },
    "voynich_cryptogram": {
        "label": "Манускрипт Войнича: ботанический криптограм",
        "prompt": "Voynich manuscript style, parchment texture, indecipherable script, surreal botanical diagrams, alchemical symbols, muted inks, aged stains",
    },
    # --- новые стили для совместимости с бекендом ---
    "storyboard": {
        "label": "Раскадровка / сториборд",
        "prompt": "storyboard sketch style, rough pencil drawings, simple linework, basic composition, film pre-production, quick visual reference, minimal detail, cinematic framing",
    },
    "neo_noir": {
        "label": "Нео-нуар (современный нуар)",
        "prompt": "neo-noir style, modern film noir, high contrast lighting, urban night scenes, rain-slicked streets, neon reflections, moody atmosphere, contemporary detective aesthetic",
    },
    "neo-noir": {
        "label": "Нео-нуар (современный нуар)",
        "prompt": "neo-noir style, modern film noir, high contrast lighting, urban night scenes, rain-slicked streets, neon reflections, moody atmosphere, contemporary detective aesthetic",
    },
    "film noir": {
        "label": "Фильм-нуар (классический)",
        "prompt": "classic film noir, 1940s-50s aesthetic, high contrast black and white, dramatic chiaroscuro, fedora hats, trench coats, cigarette smoke, venetian blind shadows, hard-boiled detective mood",
    },
    "cyberpunk": {
        "label": "Киберпанк (реалистичный)",
        "prompt": "cyberpunk aesthetic, futuristic cityscape, neon lights, rain-soaked streets, holographic displays, cybernetic enhancements, dystopian urban environment, high-tech low-life, blade runner atmosphere",
    },
    "documentary realistic": {
        "label": "Документальный реализм",
        "prompt": "documentary photography style, naturalistic lighting, authentic moments, observational camera work, real-world settings, unposed subjects, journalistic approach, truthful representation",
    },
    "horror": {
        "label": "Хоррор / ужасы",
        "prompt": "horror film aesthetic, dark atmospheric lighting, eerie shadows, unsettling mood, gothic elements, psychological tension, suspenseful composition, cinematic horror atmosphere",
    },
    "sci-fi": {
        "label": "Научная фантастика",
        "prompt": "science fiction aesthetic, futuristic technology, space age design, advanced civilizations, alien worlds, high-tech environments, speculative future, sci-fi cinematic style",
    },
    "sci_fi": {
        "label": "Научная фантастика",
        "prompt": "science fiction aesthetic, futuristic technology, space age design, advanced civilizations, alien worlds, high-tech environments, speculative future, sci-fi cinematic style",
    },
    "western": {
        "label": "Вестерн",
        "prompt": "western film style, desert landscapes, dusty frontier towns, cowboy aesthetic, wide open spaces, dramatic sunsets, horse riding, saloon interiors, classic American frontier",
    },
    "cinematic": {
        "label": "Кинематографический",
        "prompt": "cinematic composition, film photography aesthetic, dramatic lighting, depth of field, color grading, widescreen framing, professional cinematography, movie-like quality",
    },
    "documentary": {
        "label": "Документальный",
        "prompt": "documentary film style, observational cinematography, natural lighting, authentic settings, real-world locations, candid moments, journalistic approach, non-fiction aesthetic",
    },
    "stylized": {
        "label": "Стилизованный",
        "prompt": "stylized artistic approach, exaggerated forms, bold visual design, creative interpretation, artistic license, distinctive visual language, non-realistic rendering, expressive aesthetics",
    },
}

# JSON representation for logs/configs/REST
STYLES_JSON = json.dumps(STYLES, ensure_ascii=False, indent=2)


def get_style_prompt(style_name: str | None) -> str | None:
    """Get style prompt by style name.

    Args:
        style_name: Name of the style, or None.

    Returns:
        Style prompt string if style exists, None otherwise.
    """
    if style_name is None:
        return None
    style = STYLES.get(style_name)
    return style["prompt"] if style else None


def list_styles() -> Dict[str, Dict[str, str]]:
    """Get all available styles.

    Returns:
        Dictionary mapping style names to their metadata (label and prompt).
    """
    return STYLES


def list_style_labels() -> Dict[str, str]:
    """Get style names and their labels only (without prompts).

    Returns:
        Dictionary mapping style names to their labels.
    """
    return {key: value["label"] for key, value in STYLES.items()}


__all__ = [
    "STYLES",
    "STYLES_JSON",
    "DEFAULT_QUALITY_STYLE",
    "get_style_prompt",
    "list_styles",
    "list_style_labels",
]

