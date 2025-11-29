"""Configuration helpers for the Qwen image inference service."""
from __future__ import annotations

import os
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Mapping

import yaml

DEFAULT_CONFIG_PATH = Path(__file__).resolve().parent.parent.parent / "config.yaml"


@dataclass
class QualityProfile:
    """Quality preset that defines resolution and sampler parameters."""

    label: str
    description: str = ""
    width: int = 1024
    height: int = 1024
    num_inference_steps: int = 40
    true_cfg_scale: float = 4.0

    @classmethod
    def from_mapping(
        cls, data: Mapping[str, Any], fallback: "QualityProfile"
    ) -> "QualityProfile":
        merged: dict[str, Any] = {**fallback.__dict__, **dict(data)}
        return cls(**merged)


@dataclass
class ModelDefaults:
    """Default inference parameters for a diffusion pipeline.

    Attributes:
        model_id: Identifier of the model on the Hugging Face Hub.
        width: Target image width in pixels. ``None`` falls back to a runtime
            default provided by the caller.
        height: Target image height in pixels. ``None`` falls back to a runtime
            default provided by the caller.
        num_inference_steps: Number of diffusion steps per inference.
        true_cfg_scale: Classifier-free guidance scale value.
        negative_prompt: Optional negative prompt applied during inference.
        lora: Optional LoRA configuration.
    """

    model_id: str
    width: int | None = 1024
    height: int | None = 1024
    num_inference_steps: int = 40
    true_cfg_scale: float = 4.0
    negative_prompt: str | None = (
        "low quality, blurry, noisy, low resolution, distorted perspective, "
        "cropped, cut off, extra limbs, extra fingers, extra arms, deformed hands, "
        "mangled hands, deformed face, asymmetrical eyes, watermark, logo, text, "
        "caption, user interface, frame, border, camera, tripod, filming equipment"
    )
    lora: LoraConfig | None = None

    @classmethod
    def from_mapping(
        cls, data: Mapping[str, Any], fallback: "ModelDefaults"
    ) -> "ModelDefaults":
        """Create a :class:`ModelDefaults` instance from configuration data.

        Args:
            data: Mapping of configuration values for the model.
            fallback: Defaults used when a key is not present in ``data``.

        Returns:
            ModelDefaults: Merged configuration instance.
        """

        merged: dict[str, Any] = {**fallback.__dict__, **dict(data)}
        # Явно обрабатываем None значения из конфига, чтобы они не были заменены значениями по умолчанию
        for key in ("width", "height"):
            if key in data and data[key] is None:
                merged[key] = None
        # Обрабатываем LoRA конфигурацию отдельно
        if "lora" in data:
            lora_data = data["lora"]
            if lora_data and isinstance(lora_data, Mapping):
                merged["lora"] = LoraConfig(**lora_data)
            else:
                merged["lora"] = None
        return cls(**merged)


@dataclass
class LoraConfig:
    """Configuration for LoRA adapter.

    Attributes:
        enabled: Flag indicating whether LoRA should be loaded.
        model_id: Identifier of the LoRA model on the Hugging Face Hub.
        weight_name: Name of the LoRA weight file.
        adapter_name: Name to use when loading the adapter.
        default_weight: Default weight for the LoRA adapter.
    """

    enabled: bool = True
    model_id: str = ""
    weight_name: str = ""
    adapter_name: str = "angles"
    default_weight: float = 1.0


@dataclass
class CacheDiTConfig:
    """Configuration for cache-dit acceleration.

    Attributes:
        enabled: Flag indicating whether cache-dit should be activated.
    """

    enabled: bool = True


@dataclass
class RuntimeConfig:
    """Runtime controls for GPU management and switching behaviour."""

    gpu_device_id: int = 0
    default_active_model: str = "generate"
    switch_timeout_seconds: float | None = None


@dataclass
class Settings:
    """Application configuration derived from the YAML file.

    Attributes:
        generate_model: Defaults for the text-to-image pipeline.
        edit_model: Defaults for the image editing pipeline.
        cache_dit: cache-dit acceleration configuration.
        lora: LoRA adapter configuration.
    """

    generate_model: ModelDefaults = field(
        default_factory=lambda: ModelDefaults(model_id="Qwen/Qwen-Image")
    )
    edit_model: ModelDefaults = field(
        default_factory=lambda: ModelDefaults(
            model_id="Qwen/Qwen-Image-Edit-2509", width=None, height=None
        )
    )
    cache_dit: CacheDiTConfig = field(default_factory=CacheDiTConfig)
    runtime: RuntimeConfig = field(default_factory=RuntimeConfig)
    lora: LoraConfig | None = None
    quality_profiles: dict[str, QualityProfile] = field(default_factory=dict)

    @classmethod
    def from_mapping(cls, data: Mapping[str, Any]) -> "Settings":
        """Build :class:`Settings` from a dictionary structure.

        Args:
            data: Parsed configuration mapping.

        Returns:
            Settings: Fully-populated application configuration.
        """

        defaults = cls()
        runtime = RuntimeConfig(
            **{**defaults.runtime.__dict__, **data.get("runtime", {})}
        )
        generate_data = dict(data.get("generate", {}))
        edit_data = dict(data.get("edit", {}))
        model_paths = data.get("model_paths", {})
        if "generate" in model_paths:
            generate_data.setdefault("model_id", model_paths["generate"])
        if "edit" in model_paths:
            edit_data.setdefault("model_id", model_paths["edit"])
        generate = ModelDefaults.from_mapping(generate_data, defaults.generate_model)
        edit = ModelDefaults.from_mapping(edit_data, defaults.edit_model)
        cache = CacheDiTConfig(
            **{**defaults.cache_dit.__dict__, **data.get("cache_dit", {})}
        )
        # Загружаем LoRA конфигурацию из верхнего уровня
        lora_data = data.get("lora")
        lora = None
        if lora_data and isinstance(lora_data, Mapping):
            try:
                lora = LoraConfig(**lora_data)
            except Exception as exc:
                import logging
                LOGGER = logging.getLogger(__name__)
                LOGGER.error("Failed to create LoraConfig from data: %s, error: %s", lora_data, exc)
                raise
        return cls(
            generate_model=generate,
            edit_model=edit,
            cache_dit=cache,
            runtime=runtime,
            lora=lora,
        )


def _load_yaml(path: Path) -> Mapping[str, Any]:
    """Load YAML configuration from disk.

    Args:
        path: Path to the YAML configuration file.

    Returns:
        Mapping[str, Any]: Raw configuration data.

    Raises:
        FileNotFoundError: If ``path`` does not point to an existing file.
        ValueError: If the YAML root element is not a mapping.
    """

    if not path.exists():
        raise FileNotFoundError(f"Config file not found: {path}")
    with path.open("r", encoding="utf-8") as handle:
        data = yaml.safe_load(handle) or {}
    if not isinstance(data, Mapping):
        raise ValueError("Configuration file must contain a mapping at the root")
    return data


def load_settings(config_path: str | os.PathLike[str] | None = None) -> Settings:
    """Load application settings from a YAML file.

    Args:
        config_path: Optional explicit path to the configuration file. When not
            provided, the loader checks the ``QWEN_CONFIG_FILE`` environment
            variable and finally falls back to ``config.yaml`` in the project
            root.

    Returns:
        Settings: Fully initialised application settings.

    Raises:
        FileNotFoundError: If the resolved configuration path does not exist.
        ValueError: If the configuration file is not a mapping structure.
    """
    import logging
    LOGGER = logging.getLogger(__name__)
    
    env_path = os.environ.get("QWEN_CONFIG_FILE")
    resolved_path = Path(config_path or env_path or DEFAULT_CONFIG_PATH)
    LOGGER.info("Loading config from path: %s (exists: %s)", resolved_path, resolved_path.exists())
    if resolved_path.exists():
        data = _load_yaml(resolved_path)
        LOGGER.debug("Loaded config data keys: %s", list(data.keys()) if isinstance(data, Mapping) else "not a mapping")
        if "lora" in data:
            LOGGER.info("LoRA config found in YAML: %s", data.get("lora"))
    elif config_path or env_path:
        raise FileNotFoundError(f"Config file not found: {resolved_path}")
    else:
        LOGGER.warning("Config file not found at %s, using empty config", resolved_path)
        data = {}
    settings = Settings.from_mapping(data)
    LOGGER.info("Settings loaded. LoRA config: %s", settings.lora)
    # Parse quality profiles separately so they can be consumed by the API layer
    quality_profiles_cfg = {}
    raw_profiles = data.get("quality_profiles", {})
    if isinstance(raw_profiles, Mapping):
        for key, value in raw_profiles.items():
            if not isinstance(value, Mapping):
                continue
            fallback = QualityProfile(label=key)
            quality_profiles_cfg[key] = QualityProfile.from_mapping(value, fallback)
    settings.quality_profiles = quality_profiles_cfg
    return settings


__all__ = [
    "CacheDiTConfig",
    "LoraConfig",
    "QualityProfile",
    "ModelDefaults",
    "RuntimeConfig",
    "Settings",
    "load_settings",
]

