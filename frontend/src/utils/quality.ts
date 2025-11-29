import type { UiQuality } from "@/api/transformers"

export const QUALITY_TO_ENUM: Record<UiQuality, number> = {
  unset: 0,
  bad: 1,
  ok: 2,
  great: 3,
}

export const QUALITY_ORDER: UiQuality[] = ["bad", "ok", "great"]

export const getQualityLabel = (quality: UiQuality, prefix = "quality"): string => {
  const normalized = quality === "unset" ? "ok" : quality
  return `${prefix}${normalized.charAt(0).toUpperCase()}${normalized.slice(1)}`
}
