"""Pydantic models for the public HTTP API."""
from __future__ import annotations

from typing import List, Sequence

from pydantic import BaseModel, Field, model_validator

from .styles import STYLES


class GenerateRequest(BaseModel):
    """Request payload for the ``/generate`` endpoint.

    Attributes:
        prompts: Prompt string or list of prompts describing the scene.
        num_images_per_prompt: Number of images to create for each prompt.
        negative_prompt: Optional negative prompt for guidance.
        style: Optional predefined style name(s) to apply to prompts. Can be a single
            style string, list of styles (one per prompt), or None. If list is shorter
            than prompts, remaining prompts get None. If longer, extra styles are ignored.
        width: Optional custom width for the generated images.
        height: Optional custom height for the generated images.
        num_inference_steps: Optional override for diffusion steps.
        true_cfg_scale: Optional override for the guidance scale.
        seed: Optional manual seed for reproducibility.
        output_format: Expected output format; must be ``base64``.
        return_metadata: Flag controlling inclusion of metadata in the response.
    """

    prompts: Sequence[str] | str
    num_images_per_prompt: int = Field(1, ge=1, le=8)
    negative_prompt: str | None = None
    style: Sequence[str | None] | str | None = Field(
        None,
        description="Predefined style name(s) to apply to prompts. Can be a single style, list of styles (one per prompt), or None",
    )
    width: int | None = Field(None, ge=64, le=2048)
    height: int | None = Field(None, ge=64, le=2048)
    num_inference_steps: int | None = Field(None, ge=1, le=200)
    true_cfg_scale: float | None = Field(None, ge=0.0, le=20.0)
    seed: int | None = Field(None, ge=0)
    output_format: str = "base64"
    return_metadata: bool = True

    @model_validator(mode="after")
    def _normalise_prompts(self) -> "GenerateRequest":
        """Normalise the ``prompts`` field into a list of non-empty strings.

        Returns:
            GenerateRequest: Self for chaining.

        Raises:
            ValueError: If no valid prompts remain after cleaning.
        """

        prompts = self.prompts
        if isinstance(prompts, str):
            candidate = prompts.strip()
            cleaned = [candidate] if candidate else []
        else:
            cleaned = [p.strip() for p in prompts if p and p.strip()]
        if not cleaned:
            raise ValueError("At least one prompt must be provided")
        self.prompts = cleaned
        return self

    @model_validator(mode="after")
    def _normalise_styles(self) -> "GenerateRequest":
        """Normalise the ``style`` field to match the number of prompts.

        Returns:
            GenerateRequest: Self for chaining.
        """
        if self.style is None:
            # Если стиль не указан, создаем список None для всех промптов
            self.style = [None] * len(self.prompts)
        elif isinstance(self.style, str):
            # Если одна строка, применяем ко всем промптам
            self.style = [self.style] * len(self.prompts)
        else:
            # Если список, дополняем None если короче, обрезаем если длиннее
            style_list = list(self.style)
            prompts_count = len(self.prompts)
            if len(style_list) < prompts_count:
                # Дополняем None для промптов без стиля
                style_list.extend([None] * (prompts_count - len(style_list)))
            elif len(style_list) > prompts_count:
                # Обрезаем лишние стили
                style_list = style_list[:prompts_count]
            self.style = style_list
        return self

    @model_validator(mode="after")
    def _validate_output_format(self) -> "GenerateRequest":
        """Ensure that ``output_format`` remains constrained to ``base64``.

        Returns:
            GenerateRequest: Self for chaining.

        Raises:
            ValueError: If an unsupported format is requested.
        """

        if self.output_format.lower() != "base64":
            raise ValueError("Only base64 output is supported")
        return self

    @model_validator(mode="after")
    def _validate_style(self) -> "GenerateRequest":
        """Validate that all style names exist in predefined styles.

        Returns:
            GenerateRequest: Self for chaining.

        Raises:
            ValueError: If an unknown style is specified.
        """
        # После нормализации self.style всегда список
        if isinstance(self.style, (list, tuple)):
            invalid_styles = [
                s for s in self.style if s is not None and s not in STYLES
            ]
            if invalid_styles:
                available = ", ".join(sorted(STYLES.keys()))
                raise ValueError(
                    f"Unknown styles: {', '.join(invalid_styles)}. "
                    f"Available styles: {available}"
                )
        elif isinstance(self.style, str) and self.style not in STYLES:
            # Это может произойти только до нормализации, но на всякий случай
            available = ", ".join(sorted(STYLES.keys()))
            raise ValueError(
                f"Unknown style: {self.style}. Available styles: {available}"
            )
        return self


class ImageMetadata(BaseModel):
    """Metadata accompanying generated or edited images.

    Attributes:
        width: Width of the resulting images.
        height: Height of the resulting images.
        num_inference_steps: Number of diffusion steps executed.
        true_cfg_scale: Guidance scale applied during inference.
        seeds: Seeds associated with the generated images.
    """

    width: int
    height: int
    num_inference_steps: int
    true_cfg_scale: float
    seeds: List[int]


class GenerateResponse(BaseModel):
    """Response payload for the ``/generate`` endpoint.

    Attributes:
        images: Base64-encoded PNG images.
        metadata: Optional metadata describing the inference run.
    """

    images: List[str]
    metadata: ImageMetadata | None = None


class EditResponse(BaseModel):
    """Response payload for the ``/edit`` endpoint.

    Attributes:
        images: Base64-encoded edited images.
        metadata: Metadata describing the inference run.
    """

    images: List[str]
    metadata: ImageMetadata


class HealthResponse(BaseModel):
    """Response payload for the ``/health`` endpoint.

    Attributes:
        status: Current readiness status.
        active_model: Identifier of the active pipeline.
    """

    status: str
    active_model: str | None


class StyleInfo(BaseModel):
    """Information about a predefined style.

    Attributes:
        label: Human-readable label for the style.
        prompt: Style prompt text.
    """

    label: str
    prompt: str


class StylesResponse(BaseModel):
    """Response payload for the ``/styles`` endpoint.

    Attributes:
        styles: Dictionary mapping style names to their information.
    """

    styles: dict[str, StyleInfo]


class QualityProfileInfo(BaseModel):
    """Quality preset metadata for inference settings."""

    label: str
    description: str
    width: int
    height: int
    num_inference_steps: int
    true_cfg_scale: float


class ProfilesResponse(BaseModel):
    """Combined response with styles and quality profiles."""

    styles: dict[str, StyleInfo]
    qualities: dict[str, QualityProfileInfo]


__all__ = [
    "GenerateRequest",
    "GenerateResponse",
    "EditResponse",
    "ImageMetadata",
    "HealthResponse",
    "StyleInfo",
    "StylesResponse",
    "QualityProfileInfo",
    "ProfilesResponse",
]
