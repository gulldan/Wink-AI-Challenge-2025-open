"""Pipeline management for Qwen image generation and editing."""
from __future__ import annotations

import asyncio
import base64
import inspect
import io
import logging
import random
import time
from contextlib import asynccontextmanager
from dataclasses import dataclass, field
from enum import Enum
from typing import Iterable, List, Mapping, Sequence

from diffusers import DiffusionPipeline, QwenImageEditPlusPipeline, QwenImagePipeline
from fastapi.concurrency import run_in_threadpool
from PIL import Image
import torch

from .config import LoraConfig, ModelDefaults, Settings

LOGGER = logging.getLogger(__name__)


class ModelType(str, Enum):
    """Enumeration of managed diffusion pipelines."""

    GENERATE = "generate"
    EDIT = "edit"


@dataclass
class InferenceResult:
    """Container for inference outputs.

    Attributes:
        images: Generated images from the diffusion pipeline.
        seeds: Seeds used for each generated image.
        width: Output image width in pixels.
        height: Output image height in pixels.
        num_inference_steps: Number of diffusion steps executed.
        true_cfg_scale: Classifier-free guidance scale used for inference.
        timings: Mapping of pipeline stage names to execution durations in
            seconds.
        token_stats: Optional statistics describing the prompt tokenisation.
    """

    images: List[Image.Image]
    seeds: List[int]
    width: int
    height: int
    num_inference_steps: int
    true_cfg_scale: float
    timings: Mapping[str, float]
    token_stats: Mapping[str, int] | None


def _configure_torch() -> None:
    """Apply global PyTorch runtime configuration flags."""

    if torch.cuda.is_available():
        torch.backends.cuda.matmul.allow_tf32 = True
        torch.backends.cudnn.benchmark = True
        if hasattr(torch.backends.cuda, "enable_flash_sdp"):
            torch.backends.cuda.enable_flash_sdp(True)
        torch.set_float32_matmul_precision("high")


def _create_diffusion_pipeline(model_id: str) -> DiffusionPipeline:
    """Instantiate a diffusion pipeline for the provided model identifier."""

    torch_dtype = torch.bfloat16 if torch.cuda.is_available() else torch.float32
    common_kwargs: dict[str, object] = {
        "torch_dtype": torch_dtype,
        "use_safetensors": True,
    }
    if model_id == "Qwen/Qwen-Image":
        pipeline_cls = QwenImagePipeline
    elif model_id == "Qwen/Qwen-Image-Edit-2509":
        pipeline_cls = QwenImageEditPlusPipeline
    else:
        pipeline_cls = DiffusionPipeline
        common_kwargs["safety_checker"] = None

    try:
        return pipeline_cls.from_pretrained(model_id, **common_kwargs)
    except TypeError:
        fallback_kwargs = {"torch_dtype": torch_dtype}
        return pipeline_cls.from_pretrained(model_id, **fallback_kwargs)


def _apply_diffusers_optimizations(pipe: DiffusionPipeline) -> None:
    """Enable memory-saving optimisations on the diffusion pipeline.

    Args:
        pipe: Diffusion pipeline being prepared.
    """

    if hasattr(pipe, "enable_attention_slicing"):
        pipe.enable_attention_slicing()
    if hasattr(pipe, "enable_vae_slicing"):
        pipe.enable_vae_slicing()
    if hasattr(pipe, "enable_vae_tiling"):
        pipe.enable_vae_tiling()
    if hasattr(pipe, "set_progress_bar_config"):
        pipe.set_progress_bar_config(disable=True)


def _maybe_disable_safety_checker(pipe: DiffusionPipeline) -> None:
    """Disable the built-in safety checker when present.

    Args:
        pipe: Diffusion pipeline being prepared.
    """

    if hasattr(pipe, "safety_checker"):
        try:
            pipe.safety_checker = None
        except AttributeError:
            LOGGER.debug(
                "Unable to disable safety checker for %s", pipe.__class__.__name__
            )


def encode_images_to_base64(images: Iterable[Image.Image]) -> List[str]:
    """Encode images into base64 PNG strings.

    Args:
        images: Images to encode.

    Returns:
        List[str]: Base64 encoded PNG payloads.
    """

    encoded: List[str] = []
    for image in images:
        buffer = io.BytesIO()
        image.save(buffer, format="PNG")
        encoded.append(base64.b64encode(buffer.getvalue()).decode("utf-8"))
    return encoded


class PipelineWrapper:
    """Wrapper around a ``DiffusionPipeline`` with offload management.

    Attributes:
        model_config: Default configuration for the wrapped model.
        device: Target device for GPU execution.
        pipeline: Underlying diffusers pipeline instance.
    """

    def __init__(
        self,
        model_config: ModelDefaults,
        device: torch.device,
    ) -> None:
        """Instantiate the wrapper and load the underlying pipeline.

        Args:
            model_config: Defaults associated with the pipeline.
            device: Target device for GPU execution.
        """

        self.model_config = model_config
        self.device = device
        LOGGER.info("Loading pipeline %s", model_config.model_id)
        pipe = _create_diffusion_pipeline(model_config.model_id)
        _apply_diffusers_optimizations(pipe)
        _maybe_disable_safety_checker(pipe)
        pipe.to("cpu")
        self.pipeline = pipe
        self._call_parameters = set(inspect.signature(self.pipeline.__call__).parameters)
        # LoRA state management
        self._lora_config: LoraConfig | None = None
        self._lora_loaded = False
        self._lora_applied = False
        # Load LoRA weights if configured (from model_config or will be set later from settings)
        if model_config.lora and model_config.lora.enabled:
            self.load_lora_weights(model_config.lora)

    def _build_prompt_batch(
        self, prompts: Sequence[str], num_images_per_prompt: int
    ) -> List[str]:
        """Expand prompts into a batch matching the requested image count.

        Args:
            prompts: Source prompt strings.
            num_images_per_prompt: Number of images per prompt.

        Returns:
            List[str]: Prompt batch matching the number of requested images.
        """

        batch: List[str] = []
        for prompt in prompts:
            batch.extend([prompt] * num_images_per_prompt)
        return batch

    def _build_negative_prompt_batch(
        self,
        negative_prompt: str | None,
        count: int,
    ) -> List[str | None]:
        """Construct a batch of negative prompts.

        Args:
            negative_prompt: Negative prompt to duplicate.
            count: Number of generated images.

        Returns:
            List[str | None]: Batched negative prompts.
        """

        return [negative_prompt] * count

    def _build_generators(
        self,
        total: int,
        seed: int | None,
    ) -> tuple[List[int], List[torch.Generator]]:
        """Create per-image random generators.

        Args:
            total: Number of images to generate.
            seed: Optional manual seed.

        Returns:
            tuple[List[int], List[torch.Generator]]: Seeds and configured generators.
        """

        seeds: List[int] = []
        generators: List[torch.Generator] = []
        for index in range(total):
            if seed is None:
                current_seed = random.randrange(0, 2**32)
            else:
                current_seed = seed + index
            generator = torch.Generator(device=str(self.device))
            generator.manual_seed(current_seed)
            seeds.append(current_seed)
            generators.append(generator)
        return seeds, generators

    def _token_statistics(self, prompts: Sequence[str]) -> Mapping[str, int] | None:
        """Compute basic token statistics for a collection of prompts.

        Args:
            prompts: Prompts that will be provided to the pipeline.

        Returns:
            Mapping[str, int] | None: Aggregated statistics or ``None`` if a
            tokenizer is unavailable.
        """

        tokenizers = [
            getattr(self.pipeline, attr)
            for attr in ("tokenizer", "tokenizer_2")
            if hasattr(self.pipeline, attr)
        ]
        if not tokenizers:
            return None

        lengths: List[int] = []
        tokenizer = tokenizers[0]
        for prompt in prompts:
            try:
                encoded = tokenizer(prompt, add_special_tokens=True)
            except Exception:  # noqa: BLE001
                LOGGER.debug("Unable to tokenise prompt for logging statistics")
                return None
            input_ids = encoded.get("input_ids")
            if isinstance(input_ids, list):
                if input_ids and isinstance(input_ids[0], list):
                    lengths.append(len(input_ids[0]))
                else:
                    lengths.append(len(input_ids))
            else:
                return None
        if not lengths:
            return None
        total = sum(lengths)
        count = len(lengths)
        return {
            "count": count,
            "total": total,
            "min": min(lengths),
            "max": max(lengths),
            "mean": int(total / count),
        }

    def _supports(self, parameter: str) -> bool:
        """Check whether the wrapped pipeline accepts a parameter.

        Args:
            parameter: Name of the parameter to validate.

        Returns:
            bool: ``True`` if the parameter is supported by the pipeline.
        """

        return parameter in self._call_parameters or "kwargs" in self._call_parameters

    def _prepare_kwargs(self, **kwargs: object) -> dict[str, object]:
        """Filter keyword arguments to those supported by the pipeline.

        Args:
            **kwargs: Candidate keyword arguments to forward to the pipeline.

        Returns:
            dict[str, object]: Filtered keyword arguments accepted by the
            pipeline.
        """

        return {
            key: value
            for key, value in kwargs.items()
            if value is not None and self._supports(key)
        }

    def generate(
        self,
        prompts: Sequence[str],
        negative_prompt: str | None,
        width: int,
        height: int,
        num_inference_steps: int,
        true_cfg_scale: float,
        num_images_per_prompt: int,
        seed: int | None,
    ) -> InferenceResult:
        """Run the text-to-image pipeline.

        Args:
            prompts: Prompts to render.
            negative_prompt: Optional negative prompt.
            width: Target width of the generated images.
            height: Target height of the generated images.
            num_inference_steps: Number of diffusion steps.
            true_cfg_scale: Guidance scale value.
            num_images_per_prompt: Number of images for each prompt.
            seed: Optional manual seed.

        Returns:
            InferenceResult: Inference outputs and metadata.
        """

        prep_start = time.perf_counter()
        prompt_batch = self._build_prompt_batch(prompts, num_images_per_prompt)
        seeds, generators = self._build_generators(len(prompt_batch), seed)
        LOGGER.info(
            "Running pipeline %s with %d prompts (%d images total)",
            self.model_config.model_id,
            len(prompts),
            len(prompt_batch),
        )
        token_stats = self._token_statistics(prompts)
        prep_duration = time.perf_counter() - prep_start
        inference_start = time.perf_counter()
        with torch.inference_mode():
            kwargs = {
                "prompt": prompt_batch,
                "width": width,
                "height": height,
                "num_inference_steps": num_inference_steps,
                "generator": generators,
                "guidance_scale": 1.0,
                "true_cfg_scale": true_cfg_scale,
                "negative_prompt": None,
            }
            if negative_prompt is not None:
                kwargs["negative_prompt"] = self._build_negative_prompt_batch(
                    negative_prompt, len(prompt_batch)
                )
            filtered_kwargs = self._prepare_kwargs(**kwargs)
            output = self.pipeline(**filtered_kwargs)
        inference_duration = time.perf_counter() - inference_start
        images = list(output.images)
        return InferenceResult(
            images=images,
            seeds=seeds,
            width=width,
            height=height,
            num_inference_steps=num_inference_steps,
            true_cfg_scale=true_cfg_scale,
            timings={"prepare": prep_duration, "inference": inference_duration},
            token_stats=token_stats,
        )

    def edit(
        self,
        prompt: str,
        base_image: Image.Image,
        reference_images: Sequence[Image.Image],
        negative_prompt: str | None,
        num_images: int,
        num_inference_steps: int,
        true_cfg_scale: float,
        seed: int | None,
    ) -> InferenceResult:
        """Run the image editing pipeline.

        Args:
            prompt: Prompt describing the desired edit.
            base_image: Base image to modify.
            reference_images: Optional reference images for guidance.
            negative_prompt: Optional negative prompt.
            num_images: Number of result images to generate.
            num_inference_steps: Number of diffusion steps.
            true_cfg_scale: Guidance scale value.
            seed: Optional manual seed.

        Returns:
            InferenceResult: Inference outputs and metadata.
        """

        prep_start = time.perf_counter()
        prompt_batch = [prompt]
        seeds, generators = self._build_generators(num_images, seed)
        # Используем размер базового изображения, если в конфиге не указан размер
        width = base_image.width if self.model_config.width is None else self.model_config.width
        height = base_image.height if self.model_config.height is None else self.model_config.height
        kwargs = {
            "prompt": prompt_batch,
            "num_inference_steps": num_inference_steps,
            "guidance_scale": 1.0,
            "true_cfg_scale": true_cfg_scale,
            "generator": generators,
            "negative_prompt": negative_prompt,
            "num_images_per_prompt": num_images,
            "width": width,
            "height": height,
        }
        # Объединяем базовое изображение и референсные в один список для параметра image
        if reference_images:
            # Все изображения (базовое + референсные) передаются в параметр image как список
            all_images = [base_image.copy()] + [img.copy() for img in reference_images]
            kwargs["image"] = all_images
        else:
            kwargs["image"] = base_image.copy()
        filtered_kwargs = self._prepare_kwargs(**kwargs)
        token_stats = self._token_statistics([prompt])
        prep_duration = time.perf_counter() - prep_start
        inference_start = time.perf_counter()
        with torch.inference_mode():
            output = self.pipeline(**filtered_kwargs)
        inference_duration = time.perf_counter() - inference_start
        images = list(output.images)
        return InferenceResult(
            images=images,
            seeds=seeds,
            width=images[0].width if images else width,
            height=images[0].height if images else height,
            num_inference_steps=num_inference_steps,
            true_cfg_scale=true_cfg_scale,
            timings={"prepare": prep_duration, "inference": inference_duration},
            token_stats=token_stats,
        )

    def load_lora_weights(self, lora_config: LoraConfig) -> None:
        """Load LoRA weights into memory (CPU).

        Args:
            lora_config: LoRA configuration to load.
        """
        if self._lora_loaded:
            return
        self._lora_config = lora_config
        self._lora_loaded = True
        LOGGER.info(
            "LoRA weights configured: %s/%s (adapter: %s)",
            lora_config.model_id,
            lora_config.weight_name,
            lora_config.adapter_name,
        )

    def apply_lora(self, weight: float | None = None) -> None:
        """Apply LoRA adapter to the pipeline on GPU.

        Args:
            weight: LoRA weight to apply. If None, uses default from config.

        Raises:
            RuntimeError: If LoRA weights are not loaded or pipeline is not on GPU.
        """
        if not self._lora_loaded or self._lora_config is None:
            raise RuntimeError("LoRA weights not loaded")
        if self.pipeline.device.type != "cuda":
            raise RuntimeError("Pipeline must be on GPU to apply LoRA")
        lora_weight = weight if weight is not None else self._lora_config.default_weight
        
        # Пробуем сначала просто обновить вес адаптера (если он уже загружен)
        # Это быстрее, чем загружать адаптер заново
        if hasattr(self.pipeline, "set_adapters"):
            try:
                LOGGER.debug(
                    "Attempting to set LoRA adapter %s weight to %.2f (assuming already loaded)",
                    self._lora_config.adapter_name,
                    lora_weight,
                )
                self.pipeline.set_adapters(
                    [self._lora_config.adapter_name],
                    adapter_weights=[lora_weight],
                )
                self._lora_applied = True
                LOGGER.info(
                    "Updated LoRA adapter %s weight to %.2f (adapter already loaded)",
                    self._lora_config.adapter_name,
                    lora_weight,
                )
                return
            except (KeyError, AttributeError) as e:
                # Адаптер не загружен или не найден - нужно загрузить
                LOGGER.info(
                    "LoRA adapter %s not found in pipeline (KeyError/AttributeError), will load: %s",
                    self._lora_config.adapter_name,
                    e,
                )
            except Exception as e:
                # Другие ошибки - логируем и продолжаем
                LOGGER.warning(
                    "Unexpected error when setting LoRA adapter weight, will try to load: %s. Type: %s",
                    e,
                    type(e).__name__,
                )
        
        # Если LoRA не был применен и адаптер не загружен, загружаем его
        LOGGER.info(
            "Loading and applying LoRA adapter %s with weight %.2f",
            self._lora_config.adapter_name,
            lora_weight,
        )
        LOGGER.info(
            "LoRA config: model_id=%s, weight_name=%s, adapter_name=%s",
            self._lora_config.model_id,
            self._lora_config.weight_name,
            self._lora_config.adapter_name,
        )
        
        try:
            LOGGER.info("Calling pipeline.load_lora_weights...")
            self.pipeline.load_lora_weights(
                self._lora_config.model_id,
                weight_name=self._lora_config.weight_name,
                adapter_name=self._lora_config.adapter_name,
            )
            LOGGER.info("pipeline.load_lora_weights completed successfully")
        except Exception as e:
            # Если адаптер уже загружен, это может вызвать ошибку - проверяем и продолжаем
            LOGGER.warning(
                "Error loading LoRA weights (may already be loaded): %s. Type: %s",
                e,
                type(e).__name__,
            )
            # Пробуем все равно установить вес - возможно, адаптер уже загружен
            # но с другим именем или способом
        
        # Устанавливаем вес адаптера
        LOGGER.info("Setting LoRA adapter weight...")
        try:
            if hasattr(self.pipeline, "set_adapters"):
                self.pipeline.set_adapters(
                    [self._lora_config.adapter_name],
                    adapter_weights=[lora_weight],
                )
                LOGGER.info("LoRA adapter weight set successfully")
            self._lora_applied = True
        except Exception as e:
            LOGGER.error(
                "Failed to set LoRA adapter weight after loading: %s. Type: %s",
                e,
                type(e).__name__,
            )
            raise RuntimeError(
                f"Failed to apply LoRA adapter {self._lora_config.adapter_name}: {e}"
            ) from e

    def set_lora_weight(self, weight: float) -> None:
        """Set LoRA adapter weight.
        
        Args:
            weight: LoRA weight to set (0.0 to disable, >0.0 to enable).
        """
        if not self._lora_loaded or self._lora_config is None:
            LOGGER.warning("LoRA weights not loaded, cannot set weight")
            return
        if self.pipeline.device.type != "cuda":
            LOGGER.warning("Pipeline must be on GPU to set LoRA weight")
            return
        
        # Если LoRA еще не применен к пайплайну, применяем его
        if not self._lora_applied:
            LOGGER.info("LoRA not applied yet, applying with weight %.2f", weight)
            self.apply_lora(weight)
            return
        
        # Просто меняем вес уже примененного адаптера
        if hasattr(self.pipeline, "set_adapters"):
            try:
                self.pipeline.set_adapters(
                    [self._lora_config.adapter_name],
                    adapter_weights=[weight],
                )
                self._lora_applied = weight > 0.0
                LOGGER.info(
                    "Set LoRA adapter %s weight to %.2f",
                    self._lora_config.adapter_name,
                    weight,
                )
            except (KeyError, AttributeError) as e:
                LOGGER.warning(
                    "Failed to set LoRA adapter weight: %s. LoRA may not be loaded in pipeline.",
                    e
                )
                # Пытаемся применить LoRA заново
                try:
                    self.apply_lora(weight)
                except Exception as e2:
                    LOGGER.error("Failed to apply LoRA after set_adapters failed: %s", e2)

    def remove_lora(self) -> None:
        """Remove LoRA adapter from the pipeline."""
        if not self._lora_applied:
            return
        if self.pipeline.device.type == "cuda":
            LOGGER.info("Removing LoRA adapter")
            # Пробуем разные способы отключения адаптера
            if hasattr(self.pipeline, "set_adapters") and self._lora_config:
                try:
                    # Попытка 1: Установить вес адаптера в 0.0 (эффективно отключает его)
                    self.pipeline.set_adapters(
                        [self._lora_config.adapter_name],
                        adapter_weights=[0.0],
                    )
                except (KeyError, AttributeError) as e:
                    LOGGER.warning(
                        "Failed to disable adapters using set_adapters with weight 0.0: %s. "
                        "Trying alternative method.",
                        e
                    )
                    # Попытка 2: Попробовать установить пустой список (может не работать)
                    try:
                        self.pipeline.set_adapters([])
                    except (KeyError, AttributeError) as e2:
                        LOGGER.warning(
                            "Failed to disable adapters using set_adapters([]): %s. "
                            "Adapter may remain active.",
                            e2
                        )
                        # Если ничего не работает, просто сбрасываем флаг
                        # Адаптер останется загруженным, но не будет применяться
            elif hasattr(self.pipeline, "disable_adapters"):
                # Fallback для пайплайнов, которые поддерживают disable_adapters
                try:
                    self.pipeline.disable_adapters()
                except (AttributeError, KeyError) as e:
                    LOGGER.warning(
                        "Failed to disable adapters using disable_adapters(): %s",
                        e
                    )
            else:
                LOGGER.warning(
                    "Pipeline %s does not support adapter removal methods",
                    type(self.pipeline).__name__
                )
            self._lora_applied = False

    def angle(
        self,
        prompt: str,
        base_image: Image.Image,
        reference_images: Sequence[Image.Image],
        negative_prompt: str | None,
        num_images: int,
        num_inference_steps: int,
        true_cfg_scale: float,
        seed: int | None,
    ) -> InferenceResult:
        """Run the image angle editing pipeline with LoRA.

        Args:
            prompt: Prompt describing the desired camera angle change.
            base_image: Base image to modify.
            reference_images: Optional reference images for guidance.
            negative_prompt: Optional negative prompt.
            num_images: Number of result images to generate.
            num_inference_steps: Number of diffusion steps.
            true_cfg_scale: Guidance scale value.
            seed: Optional manual seed.

        Returns:
            InferenceResult: Inference outputs and metadata.
        """
        prep_start = time.perf_counter()
        prompt_batch = [prompt]
        seeds, generators = self._build_generators(num_images, seed)
        # Используем размер базового изображения, если в конфиге не указан размер
        width = base_image.width if self.model_config.width is None else self.model_config.width
        height = base_image.height if self.model_config.height is None else self.model_config.height
        kwargs = {
            "prompt": prompt_batch,
            "num_inference_steps": num_inference_steps,
            "guidance_scale": 1.0,
            "true_cfg_scale": true_cfg_scale,
            "generator": generators,
            "negative_prompt": negative_prompt,
            "num_images_per_prompt": num_images,
            "width": width,
            "height": height,
        }
        # Объединяем базовое изображение и референсные в один список для параметра image
        if reference_images:
            # Все изображения (базовое + референсные) передаются в параметр image как список
            all_images = [base_image.copy()] + [img.copy() for img in reference_images]
            kwargs["image"] = all_images
        else:
            kwargs["image"] = base_image.copy()
        filtered_kwargs = self._prepare_kwargs(**kwargs)
        token_stats = self._token_statistics([prompt])
        prep_duration = time.perf_counter() - prep_start
        inference_start = time.perf_counter()
        with torch.inference_mode():
            output = self.pipeline(**filtered_kwargs)
        inference_duration = time.perf_counter() - inference_start
        images = list(output.images)
        return InferenceResult(
            images=images,
            seeds=seeds,
            width=images[0].width if images else width,
            height=images[0].height if images else height,
            num_inference_steps=num_inference_steps,
            true_cfg_scale=true_cfg_scale,
            timings={"prepare": prep_duration, "inference": inference_duration},
            token_stats=token_stats,
        )


@dataclass
class ModelWrapper:
    """Track the device residency of a managed pipeline."""

    role: ModelType
    wrapper: PipelineWrapper
    device: torch.device
    current_device: torch.device = field(init=False)

    def __post_init__(self) -> None:
        self.wrapper.pipeline.to("cpu")
        self.current_device = torch.device("cpu")

    def is_on_gpu(self) -> bool:
        """Return whether the pipeline currently resides on the GPU."""

        return self.current_device.type == "cuda"

    def to_cpu(self) -> float:
        """Move the pipeline to CPU memory.

        Returns:
            float: Duration of the transfer in seconds.
        """

        if self.current_device.type == "cpu":
            return 0.0
        start = time.perf_counter()
        dtype = getattr(self.wrapper.pipeline, "dtype", None)
        if dtype is not None:
            self.wrapper.pipeline.to("cpu", torch_dtype=dtype)
        else:
            self.wrapper.pipeline.to("cpu")
        self.current_device = torch.device("cpu")
        if torch.cuda.is_available():
            torch.cuda.empty_cache()
        return time.perf_counter() - start

    def to_gpu(self) -> float:
        """Move the pipeline to the configured GPU.

        Returns:
            float: Duration of the transfer in seconds.
        """

        if self.current_device == self.device:
            return 0.0
        start = time.perf_counter()
        dtype = getattr(self.wrapper.pipeline, "dtype", None)
        if dtype is not None:
            self.wrapper.pipeline.to(self.device, torch_dtype=dtype)
        else:
            self.wrapper.pipeline.to(self.device)
        self.current_device = self.device
        if torch.cuda.is_available():
            torch.cuda.synchronize(self.device)
        return time.perf_counter() - start


class PipelineManager:
    """Manage the lifecycle of diffusion pipelines with GPU locking."""

    def __init__(self, settings: Settings) -> None:
        """Initialise the manager with explicit GPU placement controls."""

        if not torch.cuda.is_available():
            raise RuntimeError("CUDA-capable device is required to run the service")
        _configure_torch()
        self._settings = settings
        gpu_index = settings.runtime.gpu_device_id
        if gpu_index < 0:
            raise RuntimeError("gpu_device_id must be non-negative")
        available = torch.cuda.device_count()
        if available <= gpu_index:
            raise RuntimeError(
                f"Requested GPU index {gpu_index} but only {available} devices detected"
            )
        self.device = torch.device(f"cuda:{gpu_index}")
        self._lock = asyncio.Lock()
        self._models: dict[ModelType, ModelWrapper] = {}
        self._active: ModelType | None = None
        self._switch_timeout = settings.runtime.switch_timeout_seconds

    def _load_pipelines_sync(self) -> None:
        """Synchronously load the diffusion pipelines into memory."""

        generate_wrapper = PipelineWrapper(
            model_config=self._settings.generate_model,
            device=self.device,
        )
        edit_wrapper = PipelineWrapper(
            model_config=self._settings.edit_model,
            device=self.device,
        )
        models = {
            ModelType.GENERATE: ModelWrapper(
                role=ModelType.GENERATE,
                wrapper=generate_wrapper,
                device=self.device,
            ),
            ModelType.EDIT: ModelWrapper(
                role=ModelType.EDIT,
                wrapper=edit_wrapper,
                device=self.device,
            ),
        }
        if self._settings.cache_dit.enabled:
            try:
                import cache_dit

                cache_dit.enable_cache(generate_wrapper.pipeline)
                cache_dit.enable_cache(edit_wrapper.pipeline)
                LOGGER.info("cache-dit acceleration enabled")
            except Exception as exc:  # noqa: BLE001
                LOGGER.warning(
                    "cache-dit init failed: %s; continuing without cache", exc
                )
        
        # Загружаем и применяем LoRA для edit модели, если настроено
        if self._settings.lora and self._settings.lora.enabled:
            if not edit_wrapper._lora_loaded:
                LOGGER.info("Loading LoRA weights for edit pipeline...")
                edit_wrapper.load_lora_weights(self._settings.lora)
            
            if edit_wrapper._lora_loaded:
                LOGGER.info(
                    "LoRA weights loaded: %s/%s (adapter: %s)",
                    edit_wrapper._lora_config.model_id if edit_wrapper._lora_config else "unknown",
                    edit_wrapper._lora_config.weight_name if edit_wrapper._lora_config else "unknown",
                    edit_wrapper._lora_config.adapter_name if edit_wrapper._lora_config else "unknown",
                )
                # Временно переносим на GPU для применения LoRA, затем обратно на CPU
                LOGGER.info("Applying LoRA to edit pipeline (temporary GPU transfer)...")
                edit_wrapper.pipeline.to(self.device)
                try:
                    edit_wrapper.apply_lora(weight=0.0)  # Применяем с весом 0.0 по умолчанию
                    LOGGER.info("LoRA applied to edit pipeline with weight 0.0")
                except Exception as e:
                    LOGGER.error("Failed to apply LoRA during initialization: %s", e)
                    raise
                finally:
                    edit_wrapper.pipeline.to("cpu")
            else:
                LOGGER.warning(
                    "Failed to load LoRA weights despite configuration being present"
                )
        else:
            LOGGER.info("LoRA is not configured or disabled")
        
        self._models = models
        default_role_name = self._settings.runtime.default_active_model
        try:
            default_role = ModelType(default_role_name)
        except ValueError:
            LOGGER.warning(
                "Unknown default_active_model '%s'; defaulting to 'generate'",
                default_role_name,
            )
            default_role = ModelType.GENERATE
        default_wrapper = self._models[default_role]
        LOGGER.info(
            "Priming %s pipeline on GPU device %s",
            default_role.value,
            self.device,
        )
        default_wrapper.to_gpu()
        self._active = default_role

    async def load_pipelines(self) -> None:
        """Asynchronously load the diffusion pipelines into memory."""

        if self.is_ready:
            return
        await run_in_threadpool(self._load_pipelines_sync)

    @property
    def active_model(self) -> ModelType | None:
        """Currently active model type."""

        return self._active

    @property
    def is_ready(self) -> bool:
        """Whether the pipelines have been initialised."""

        return bool(self._models)

    @property
    def settings(self) -> Settings:
        """Access the loaded settings."""

        return self._settings

    @asynccontextmanager
    async def use(
        self, model: ModelType, apply_lora: bool = False
    ) -> Iterable[PipelineWrapper]:
        """Context manager guarding exclusive access to a pipeline.

        Args:
            model: Model type to activate.
            apply_lora: Whether to apply LoRA adapter (only for EDIT model).
        """

        async with self._lock:
            if model not in self._models:
                raise RuntimeError(f"Pipeline {model.value} not initialised")
            activation = self._activate(model, apply_lora=apply_lora)
            if self._switch_timeout is not None:
                await asyncio.wait_for(activation, timeout=self._switch_timeout)
            else:
                await activation
            yield self._models[model].wrapper

    async def _activate(self, model: ModelType, apply_lora: bool = False) -> None:
        """Ensure the requested pipeline resides on the GPU.

        Args:
            model: Model type to activate.
            apply_lora: Whether to apply LoRA adapter (only for EDIT model).
        """

        target = self._models[model]
        current = self._models.get(self._active) if self._active else None

        # Handle model switching
        if self._active != model or not target.is_on_gpu():
            if current and current.is_on_gpu():
                duration = await run_in_threadpool(current.to_cpu)
                LOGGER.info(
                    "Moved %s pipeline to CPU in %.2fs",
                    current.role.value,
                    duration,
                )
            duration = await run_in_threadpool(target.to_gpu)
            LOGGER.info(
                "Moved %s pipeline to GPU in %.2fs",
                target.role.value,
                duration,
            )
            if torch.cuda.is_available():
                try:
                    allocated = torch.cuda.memory_allocated(self.device)
                except Exception:  # noqa: BLE001
                    allocated = None
                else:
                    LOGGER.info(
                        "gpu_memory_bytes=%s device=%s active=%s",
                        allocated,
                        self.device,
                        model.value,
                    )
            self._active = model

        # Handle LoRA for edit model - просто меняем вес (LoRA уже применен при инициализации)
        if model == ModelType.EDIT:
            if target.wrapper._lora_loaded and target.wrapper._lora_config:
                # Определяем вес: если apply_lora=True, используем дефолтный вес, иначе 0.0
                if apply_lora:
                    weight = target.wrapper._lora_config.default_weight
                else:
                    weight = 0.0
                
                # Устанавливаем вес LoRA (он уже применен при инициализации)
                await run_in_threadpool(target.wrapper.set_lora_weight, weight)
                LOGGER.info(
                    "Set LoRA weight to %.2f for edit pipeline (apply_lora=%s)",
                    weight,
                    apply_lora,
                )
            elif apply_lora:
                LOGGER.warning(
                    "LoRA weights not loaded, cannot apply LoRA. "
                    "Check configuration: lora.enabled should be true"
                )

    async def generate(
        self,
        prompts: Sequence[str],
        negative_prompt: str | None,
        num_images_per_prompt: int,
        width: int,
        height: int,
        num_inference_steps: int,
        true_cfg_scale: float,
        seed: int | None,
    ) -> InferenceResult:
        """Execute the text-to-image pipeline under the GPU lock.

        Args:
            prompts: Prompts to render.
            negative_prompt: Optional negative prompt string.
            num_images_per_prompt: Number of images per prompt.
            width: Target width of the generated images.
            height: Target height of the generated images.
            num_inference_steps: Number of diffusion steps.
            true_cfg_scale: Guidance scale value.
            seed: Optional manual seed.

        Returns:
            InferenceResult: Output images and associated metadata.
        """

        async with self.use(ModelType.GENERATE) as pipeline:
            return await run_in_threadpool(
                pipeline.generate,
                prompts,
                negative_prompt,
                width,
                height,
                num_inference_steps,
                true_cfg_scale,
                num_images_per_prompt,
                seed,
            )

    async def edit(
        self,
        prompt: str,
        base_image: Image.Image,
        reference_images: Sequence[Image.Image],
        negative_prompt: str | None,
        num_images: int,
        num_inference_steps: int,
        true_cfg_scale: float,
        seed: int | None,
    ) -> InferenceResult:
        """Execute the image-editing pipeline under the GPU lock.

        Args:
            prompt: Prompt describing the edit.
            base_image: Base image to modify.
            reference_images: Optional reference images.
            negative_prompt: Optional negative prompt string.
            num_images: Number of images to produce.
            num_inference_steps: Number of diffusion steps.
            true_cfg_scale: Guidance scale value.
            seed: Optional manual seed.

        Returns:
            InferenceResult: Output images and associated metadata.
        """

        async with self.use(ModelType.EDIT, apply_lora=False) as pipeline:
            return await run_in_threadpool(
                pipeline.edit,
                prompt,
                base_image,
                reference_images,
                negative_prompt,
                num_images,
                num_inference_steps,
                true_cfg_scale,
                seed,
            )

    async def angle(
        self,
        prompt: str,
        base_image: Image.Image,
        reference_images: Sequence[Image.Image],
        negative_prompt: str | None,
        num_images: int,
        num_inference_steps: int,
        true_cfg_scale: float,
        seed: int | None,
        lora_weight: float | None = None,
    ) -> InferenceResult:
        """Execute the image angle editing pipeline with LoRA under the GPU lock.

        Args:
            prompt: Prompt describing the camera angle change.
            base_image: Base image to modify.
            reference_images: Optional reference images.
            negative_prompt: Optional negative prompt string.
            num_images: Number of images to produce.
            num_inference_steps: Number of diffusion steps.
            true_cfg_scale: Guidance scale value.
            seed: Optional manual seed.
            lora_weight: Optional LoRA weight override.

        Returns:
            InferenceResult: Output images and associated metadata.
        """

        # Проверяем, что LoRA настроен и включен
        lora_config = self._settings.lora
        LOGGER.debug("LoRA config check: lora_config=%s", lora_config)
        if lora_config is None:
            LOGGER.error("LoRA configuration is None. Settings: %s", self._settings)
            raise RuntimeError(
                "LoRA is not configured. "
                "Add lora section in config.yaml to use /angle endpoint"
            )
        if not lora_config.enabled:
            raise RuntimeError(
                "LoRA is disabled. "
                "Set lora.enabled: true in config.yaml to use /angle endpoint"
            )
        if not lora_config.model_id:
            raise RuntimeError(
                "LoRA model_id is not configured. "
                "Set lora.model_id in config.yaml to use /angle endpoint"
            )
        
        # Убеждаемся, что pipelines загружены
        if not self.is_ready:
            await self.load_pipelines()
        
        # Проверяем, что LoRA веса загружены (должны быть загружены при старте)
        edit_wrapper = self._models[ModelType.EDIT].wrapper
        if not edit_wrapper._lora_loaded:
            # Попытка загрузить веса, если они не загружены
            LOGGER.warning(
                "LoRA weights not loaded, attempting to load now..."
            )
            edit_wrapper.load_lora_weights(lora_config)
            if not edit_wrapper._lora_loaded:
                raise RuntimeError(
                    "Failed to load LoRA weights. "
                    "Please check configuration and restart the service."
                )
        
        # Определяем вес LoRA
        if lora_weight is not None:
            weight = lora_weight
        else:
            weight = self._settings.lora.default_weight
        
        # Используем edit модель с LoRA (apply_lora=True означает использовать дефолтный вес)
        # Но если указан кастомный вес, мы применим его после активации
        use_default_weight = lora_weight is None or lora_weight == self._settings.lora.default_weight
        
        async with self.use(ModelType.EDIT, apply_lora=use_default_weight) as pipeline:
            # Если нужен кастомный вес, устанавливаем его
            if not use_default_weight:
                await run_in_threadpool(pipeline.set_lora_weight, weight)
            
            return await run_in_threadpool(
                pipeline.angle,
                prompt,
                base_image,
                reference_images,
                negative_prompt,
                num_images,
                num_inference_steps,
                true_cfg_scale,
                seed,
            )


__all__ = [
    "PipelineManager",
    "InferenceResult",
    "ModelType",
    "encode_images_to_base64",
]
