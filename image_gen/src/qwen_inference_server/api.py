"""FastAPI application exposing Qwen image generation services."""
from __future__ import annotations

import asyncio
import io
import logging
import time
from typing import Any, Dict, List

from fastapi import Depends, FastAPI, File, Form, HTTPException, Request, UploadFile
from fastapi.responses import JSONResponse
from PIL import Image

from .config import load_settings
from .pipelines import PipelineManager, encode_images_to_base64
from .schemas import (
    EditResponse,
    GenerateRequest,
    GenerateResponse,
    HealthResponse,
    ImageMetadata,
    ProfilesResponse,
    QualityProfileInfo,
    StyleInfo,
    StylesResponse,
)
from .styles import DEFAULT_QUALITY_STYLE, get_style_prompt, list_styles

LOGGER = logging.getLogger(__name__)

app = FastAPI(
    title="Qwen Image Inference Server",
    version="0.1.0",
)

_settings = load_settings()
_manager: PipelineManager | None = None
_startup_lock = asyncio.Lock()


def _get_or_create_manager() -> PipelineManager:
    """Get or create the pipeline manager instance (lazy initialization).

    Returns:
        PipelineManager: The pipeline manager instance.
    """
    global _manager
    if _manager is None:
        _manager = PipelineManager(_settings)
    return _manager


class RequestProfiler:
    """Utility for collecting duration metrics across request stages.

    Attributes:
        label: Human-readable label for the profiled request.
        steps: Recorded step durations keyed by step name.
    """

    def __init__(self, label: str) -> None:
        """Initialise the profiler.

        Args:
            label: Identifier used when logging the aggregated data.
        """

        self.label = label
        self._start = time.perf_counter()
        self.steps: Dict[str, float] = {}

    def add_step(self, name: str, duration: float) -> None:
        """Record a named step duration.

        Args:
            name: Identifier for the stage.
            duration: Duration in seconds.
        """

        self.steps[name] = duration

    def log(self, **extra: Any) -> None:
        """Emit a structured log entry for the profiled request.

        Args:
            **extra: Additional key-value pairs to append to the log line.
        """

        total = time.perf_counter() - self._start
        step_payload = " ".join(f"{key}={value:.3f}s" for key, value in self.steps.items())
        extra_payload = " ".join(f"{key}={value}" for key, value in extra.items())
        LOGGER.info(
            "event=%s total=%.3fs %s %s",
            self.label,
            total,
            step_payload,
            extra_payload,
        )


async def get_manager() -> PipelineManager:
    """Retrieve the global pipeline manager instance.

    Returns:
        PipelineManager: Shared pipeline manager used by the application.
    """

    return _get_or_create_manager()


@app.on_event("startup")
async def startup_event() -> None:
    """Lazy-load pipelines during the FastAPI startup phase."""

    async with _startup_lock:
        manager = _get_or_create_manager()
        if not manager.is_ready:
            LOGGER.info("Initialising diffusion pipelines")
            await manager.load_pipelines()


def _resolve_negative_prompt(
    provided: str | None,
    default: str | None,
) -> str | None:
    """Resolve the negative prompt, falling back to defaults when necessary.

    Args:
        provided: Prompt supplied by the client.
        default: Default prompt from configuration.

    Returns:
        str | None: Cleaned negative prompt or ``None``.
    """

    if provided is not None:
        stripped = provided.strip()
        return stripped or None
    return default


def _normalise_dimensions(
    width: int | None,
    height: int | None,
    defaults_width: int,
    defaults_height: int,
) -> tuple[int, int]:
    """Normalise optional dimensions by applying defaults when missing.

    Args:
        width: Requested width from the client.
        height: Requested height from the client.
        defaults_width: Default width from configuration.
        defaults_height: Default height from configuration.

    Returns:
        tuple[int, int]: Resolved width and height.
    """

    return (
        width if width is not None else defaults_width,
        height if height is not None else defaults_height,
    )


def _ensure_base64(output_format: str) -> None:
    """Validate that the output format is base64 for the MVP scope.

    Args:
        output_format: Output format requested by the client.

    Raises:
        HTTPException: If the format is not ``base64``.
    """

    if output_format.lower() != "base64":
        raise HTTPException(status_code=400, detail="Only base64 output is supported")


def _apply_style_to_prompts(
    prompts: List[str], styles: List[str | None]
) -> List[str]:
    """Apply style prompts to user prompts if styles are specified.

    Args:
        prompts: User-provided prompts.
        styles: List of style names (one per prompt), None means default quality style.

    Returns:
        List[str]: Prompts with styles applied (if styles specified) or default quality style.
    """
    if len(prompts) != len(styles):
        LOGGER.warning(
            "Mismatch between prompts (%d) and styles (%d) count, "
            "truncating or padding styles",
            len(prompts),
            len(styles),
        )
        # Приводим к одной длине
        min_len = min(len(prompts), len(styles))
        prompts = prompts[:min_len]
        styles = styles[:min_len]

    result = []
    for prompt, style in zip(prompts, styles):
        if style is None:
            # Применяем дефолтный стиль качества вместо отсутствия стиля
            result.append(f"{prompt}, {DEFAULT_QUALITY_STYLE}")
        else:
            style_prompt = get_style_prompt(style)
            if style_prompt is None:
                LOGGER.warning(
                    "Style %s not found, using default quality style for prompt",
                    style,
                )
                result.append(f"{prompt}, {DEFAULT_QUALITY_STYLE}")
            else:
                result.append(f"{prompt}, {style_prompt}")

    return result


def build_camera_prompt(
    prompt: str | None,
    rotate_deg: int = 0,
    move_forward: int = 0,
    vertical_tilt: int = 0,
) -> str:
    """Build a camera control prompt from numeric parameters or use provided prompt.

    Args:
        prompt: Optional text prompt. If provided, it will be used as-is.
        rotate_deg: Camera rotation in degrees. Positive = left, negative = right.
        move_forward: Camera forward movement. >5 = close-up, >=1 = move forward.
        vertical_tilt: Vertical camera tilt. <=-1 = top-down, >=1 = low-angle.

    Returns:
        str: Generated or provided camera control prompt.
    """
    if prompt is not None and prompt.strip():
        return prompt.strip()

    parts = []

    # Camera rotation
    if rotate_deg > 0:
        parts.append(f"Rotate the camera {rotate_deg} degrees to the left.")
    elif rotate_deg < 0:
        parts.append(f"Rotate the camera {abs(rotate_deg)} degrees to the right.")

    # Camera forward movement
    if move_forward > 5:
        parts.append("Turn the camera to a close-up.")
    elif move_forward >= 1:
        parts.append("Move the camera forward.")

    # Vertical camera tilt
    if vertical_tilt <= -1:
        parts.append("Turn the camera to a top-down view.")
    elif vertical_tilt >= 1:
        parts.append("Move the camera down.")

    return " ".join(parts) if parts else ""


@app.post(
    "/generate",
    response_model=GenerateResponse,
    summary="Generate images",
    description=(
        "Create one or more images from text prompts using the Qwen/Qwen-Image "
        "diffusion pipeline. The endpoint returns base64-encoded PNG "
        "payloads along with optional metadata about the generation run."
    ),
)
async def generate(
    request: GenerateRequest,
    manager: PipelineManager = Depends(get_manager),
) -> GenerateResponse:
    """Handle text-to-image generation requests.

    Args:
        request: Validated request payload.
        manager: Pipeline manager injected by FastAPI.

    Returns:
        GenerateResponse: Response containing generated images and metadata.

    Raises:
        HTTPException: If validation fails or the request specifies an
            unsupported output format.
    """

    _ensure_base64(request.output_format)
    if not manager.is_ready:
        await manager.load_pipelines()

    width, height = _normalise_dimensions(
        request.width,
        request.height,
        manager.settings.generate_model.width,
        manager.settings.generate_model.height,
    )
    negative_prompt = _resolve_negative_prompt(
        request.negative_prompt,
        manager.settings.generate_model.negative_prompt,
    )

    if request.true_cfg_scale is not None:
        cfg_scale = request.true_cfg_scale
    else:
        cfg_scale = manager.settings.generate_model.true_cfg_scale

    # Apply style to prompts if specified
    # request.style уже нормализован в список той же длины, что и prompts
    styles_list = list(request.style)
    prompts_with_style = _apply_style_to_prompts(
        list(request.prompts), styles_list
    )
    applied_styles = [s for s in styles_list if s is not None]
    if applied_styles:
        LOGGER.info(
            "Applied styles %s to %d prompts",
            applied_styles,
            len(prompts_with_style),
        )

    profiler = RequestProfiler("generate")
    try:
        result = await manager.generate(
            prompts=prompts_with_style,
            negative_prompt=negative_prompt,
            num_images_per_prompt=request.num_images_per_prompt,
            width=width,
            height=height,
            num_inference_steps=
            request.num_inference_steps or manager.settings.generate_model.num_inference_steps,
            true_cfg_scale=cfg_scale,
            seed=request.seed,
        )
    except ValueError as exc:
        raise HTTPException(status_code=400, detail=str(exc)) from exc
    profiler.add_step("prepare", result.timings.get("prepare", 0.0))
    profiler.add_step("inference", result.timings.get("inference", 0.0))
    encode_start = time.perf_counter()
    images_b64 = encode_images_to_base64(result.images)
    profiler.add_step("encode", time.perf_counter() - encode_start)
    metadata = None
    if request.return_metadata:
        metadata = ImageMetadata(
            width=result.width,
            height=result.height,
            num_inference_steps=result.num_inference_steps,
            true_cfg_scale=result.true_cfg_scale,
            seeds=result.seeds,
        )
    total_images = len(request.prompts) * request.num_images_per_prompt
    token_stats = result.token_stats or {}
    profiler.log(
        prompts=len(request.prompts),
        images=total_images,
        width=result.width,
        height=result.height,
        cache_dit=manager.settings.cache_dit.enabled,
        tokens_total=token_stats.get("total", 0),
        tokens_mean=token_stats.get("mean", 0),
        tokens_max=token_stats.get("max", 0),
    )
    return GenerateResponse(images=images_b64, metadata=metadata)


async def _load_image(file: UploadFile) -> Image.Image:
    """Load an uploaded image into memory.

    Args:
        file: Uploaded file from the client request.

    Returns:
        Image.Image: Loaded PIL image in RGB mode.
    """

    data = await file.read()
    image = Image.open(io.BytesIO(data))
    image.load()
    if image.mode != "RGB":
        image = image.convert("RGB")
    await file.close()
    return image


@app.post(
    "/edit",
    response_model=EditResponse,
    summary="Edit an image",
    description=(
        "Modify a base image using the Qwen/Qwen-Image-Edit-2509 pipeline. The "
        "request accepts a mandatory base image, optional reference images, "
        "and a text prompt describing the desired edit."
    ),
)
async def edit(
    photo: UploadFile = File(...),
    refs: List[UploadFile] | None = File(default=None),
    prompt: str = Form(...),
    negative_prompt: str | None = Form(None),
    num_images: int = Form(1, ge=1, le=8),
    num_inference_steps: int | None = Form(None),
    true_cfg_scale: float | None = Form(None),
    seed: int | None = Form(None),
    output_format: str = Form("base64"),
    manager: PipelineManager = Depends(get_manager),
) -> EditResponse:
    """Handle image-editing requests.

    Args:
        photo: Base image to transform.
        refs: Optional reference images supplied by the client.
        prompt: Prompt describing the intended modification.
        negative_prompt: Optional negative prompt override.
        num_images: Number of images to produce.
        num_inference_steps: Optional override for diffusion steps.
        true_cfg_scale: Optional override for the guidance scale.
        seed: Optional manual seed.
        output_format: Requested output format (must be ``base64``).
        manager: Pipeline manager injected by FastAPI.

    Returns:
        EditResponse: Response containing edited images and metadata.

    Raises:
        HTTPException: If the prompt is empty or an unsupported format is
            requested.
    """

    _ensure_base64(output_format)
    if not manager.is_ready:
        await manager.load_pipelines()

    base_image = await _load_image(photo)
    reference_images: List[Image.Image] = []
    if refs:
        for ref in refs:
            reference_images.append(await _load_image(ref))

    prompt_clean = prompt.strip()
    if not prompt_clean:
        raise HTTPException(status_code=400, detail="Prompt must not be empty")

    negative = _resolve_negative_prompt(
        negative_prompt,
        manager.settings.edit_model.negative_prompt,
    )

    inference_steps = (
        num_inference_steps or manager.settings.edit_model.num_inference_steps
    )
    if true_cfg_scale is not None:
        cfg_scale = true_cfg_scale
    else:
        cfg_scale = manager.settings.edit_model.true_cfg_scale

    profiler = RequestProfiler("edit")
    result = await manager.edit(
        prompt=prompt_clean,
        base_image=base_image,
        reference_images=reference_images,
        negative_prompt=negative,
        num_images=num_images,
        num_inference_steps=inference_steps,
        true_cfg_scale=cfg_scale,
        seed=seed,
    )
    profiler.add_step("prepare", result.timings.get("prepare", 0.0))
    profiler.add_step("inference", result.timings.get("inference", 0.0))
    encode_start = time.perf_counter()
    images_b64 = encode_images_to_base64(result.images)
    profiler.add_step("encode", time.perf_counter() - encode_start)
    metadata = ImageMetadata(
        width=result.width,
        height=result.height,
        num_inference_steps=result.num_inference_steps,
        true_cfg_scale=result.true_cfg_scale,
        seeds=result.seeds,
    )
    token_stats = result.token_stats or {}
    profiler.log(
        prompt_tokens=token_stats.get("total", 0),
        prompt_tokens_max=token_stats.get("max", 0),
        images=num_images,
        base_width=base_image.width,
        base_height=base_image.height,
        cache_dit=manager.settings.cache_dit.enabled,
        reference_images=len(reference_images),
    )
    return EditResponse(images=images_b64, metadata=metadata)


@app.post(
    "/angle",
    response_model=EditResponse,
    summary="Change camera angle",
    description=(
        "Modify camera angle of an image using the Qwen/Qwen-Image-Edit-2509 pipeline "
        "with LoRA adapter for camera control. The request accepts a mandatory base image, "
        "optional reference images, and either a text prompt or numeric camera parameters "
        "(rotation, forward movement, vertical tilt)."
    ),
)
async def angle(
    photo: UploadFile = File(...),
    refs: List[UploadFile] | None = File(default=None),
    prompt: str | None = Form(None),
    rotate_deg: int = Form(0),
    move_forward: int = Form(0),
    vertical_tilt: int = Form(0),
    negative_prompt: str | None = Form(None),
    num_images: int = Form(1, ge=1, le=8),
    num_inference_steps: int | None = Form(None),
    true_cfg_scale: float | None = Form(None),
    seed: int | None = Form(None),
    lora_weight: float = Form(1.0, ge=0.0, le=2.0),
    output_format: str = Form("base64"),
    manager: PipelineManager = Depends(get_manager),
) -> EditResponse:
    """Handle camera angle change requests.

    Args:
        photo: Base image to transform.
        refs: Optional reference images supplied by the client.
        prompt: Optional text prompt. If provided, used as-is; otherwise generated from
            numeric parameters.
        rotate_deg: Camera rotation in degrees (positive = left, negative = right).
        move_forward: Camera forward movement (>5 = close-up, >=1 = move forward).
        vertical_tilt: Vertical camera tilt (<=-1 = top-down, >=1 = low-angle).
        negative_prompt: Optional negative prompt override.
        num_images: Number of images to produce.
        num_inference_steps: Optional override for diffusion steps.
        true_cfg_scale: Optional override for the guidance scale.
        seed: Optional manual seed.
        lora_weight: LoRA adapter weight (0.0-2.0).
        output_format: Requested output format (must be ``base64``).
        manager: Pipeline manager injected by FastAPI.

    Returns:
        EditResponse: Response containing edited images and metadata.

    Raises:
        HTTPException: If the prompt is empty or an unsupported format is requested.
    """

    _ensure_base64(output_format)
    if not manager.is_ready:
        await manager.load_pipelines()

    base_image = await _load_image(photo)
    reference_images: List[Image.Image] = []
    if refs:
        for ref in refs:
            reference_images.append(await _load_image(ref))

    # Generate prompt from numeric parameters if not provided
    prompt_clean = build_camera_prompt(
        prompt=prompt,
        rotate_deg=rotate_deg,
        move_forward=move_forward,
        vertical_tilt=vertical_tilt,
    )
    if not prompt_clean:
        raise HTTPException(
            status_code=400,
            detail="Either prompt or camera parameters (rotate_deg, move_forward, vertical_tilt) must be provided",
        )

    negative = _resolve_negative_prompt(
        negative_prompt,
        manager.settings.edit_model.negative_prompt,
    )

    inference_steps = (
        num_inference_steps or manager.settings.edit_model.num_inference_steps
    )
    if true_cfg_scale is not None:
        cfg_scale = true_cfg_scale
    else:
        cfg_scale = manager.settings.edit_model.true_cfg_scale

    profiler = RequestProfiler("angle")
    result = await manager.angle(
        prompt=prompt_clean,
        base_image=base_image,
        reference_images=reference_images,
        negative_prompt=negative,
        num_images=num_images,
        num_inference_steps=inference_steps,
        true_cfg_scale=cfg_scale,
        seed=seed,
        lora_weight=lora_weight,
    )
    profiler.add_step("prepare", result.timings.get("prepare", 0.0))
    profiler.add_step("inference", result.timings.get("inference", 0.0))
    encode_start = time.perf_counter()
    images_b64 = encode_images_to_base64(result.images)
    profiler.add_step("encode", time.perf_counter() - encode_start)
    metadata = ImageMetadata(
        width=result.width,
        height=result.height,
        num_inference_steps=result.num_inference_steps,
        true_cfg_scale=result.true_cfg_scale,
        seeds=result.seeds,
    )
    token_stats = result.token_stats or {}
    profiler.log(
        prompt_tokens=token_stats.get("total", 0),
        prompt_tokens_max=token_stats.get("max", 0),
        images=num_images,
        base_width=base_image.width,
        base_height=base_image.height,
        cache_dit=manager.settings.cache_dit.enabled,
        reference_images=len(reference_images),
        lora_weight=lora_weight,
    )
    return EditResponse(images=images_b64, metadata=metadata)


@app.get(
    "/styles",
    response_model=StylesResponse,
    summary="List predefined styles",
    description=(
        "Get a list of all available predefined styles that can be applied to "
        "generation prompts via the `style` parameter in the `/generate` endpoint."
    ),
)
async def get_styles() -> StylesResponse:
    """Return all available predefined styles.

    Returns:
        StylesResponse: Dictionary mapping style names to their information.
    """
    styles_dict = list_styles()
    return StylesResponse(
        styles={
            name: StyleInfo(label=info["label"], prompt=info["prompt"])
            for name, info in styles_dict.items()
        }
    )


@app.get(
    "/profiles",
    response_model=ProfilesResponse,
    summary="List styles and quality presets",
    description=(
        "Return both predefined artistic styles and quality presets so that external "
        "clients can stay in sync with the inference server parameters."
    ),
)
async def get_profiles() -> ProfilesResponse:
    """Return combined style and quality profile information."""

    styles_dict = list_styles()
    style_payload = {
        name: StyleInfo(label=info["label"], prompt=info["prompt"])
        for name, info in styles_dict.items()
    }
    qualities: dict[str, QualityProfileInfo] = {}
    if _settings.quality_profiles:
        for key, profile in _settings.quality_profiles.items():
            qualities[key] = QualityProfileInfo(
                label=profile.label,
                description=profile.description,
                width=profile.width,
                height=profile.height,
                num_inference_steps=profile.num_inference_steps,
                true_cfg_scale=profile.true_cfg_scale,
            )
    return ProfilesResponse(styles=style_payload, qualities=qualities)


@app.get(
    "/health",
    response_model=HealthResponse,
    summary="Service health",
    description=(
        "Report whether the pipelines have been initialised and which model is "
        "currently active on the GPU."
    ),
)
async def health(manager: PipelineManager = Depends(get_manager)) -> HealthResponse:
    """Return application health information.

    Args:
        manager: Pipeline manager injected by FastAPI.

    Returns:
        HealthResponse: Current readiness and active model information.
    """

    status = "initialising" if not manager.is_ready else "ok"
    active = manager.active_model.value if manager.active_model else None
    return HealthResponse(status=status, active_model=active)


@app.exception_handler(ValueError)
async def value_error_handler(_: Request, exc: ValueError) -> JSONResponse:
    """Convert ``ValueError`` exceptions into HTTP 400 responses.

    Args:
        _: Incoming HTTP request (unused).
        exc: Raised ``ValueError`` instance.

    Returns:
        JSONResponse: Response with a 400 status code and error details.
    """

    return JSONResponse(status_code=400, content={"detail": str(exc)})


__all__ = ["app"]
