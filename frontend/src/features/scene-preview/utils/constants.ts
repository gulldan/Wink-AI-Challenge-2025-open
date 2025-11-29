import type { UiQuality } from "@/api/transformers"

export const QUALITY_TO_LEVEL: Record<string, number> = {
  sketch: 1,
  standard: 2,
  premium: 3,
}

export const FIDELITY_TO_UI_QUALITY: Record<string, UiQuality> = {
  sketch: "bad",
  standard: "ok",
  premium: "great",
}

export const UI_QUALITY_ORDER: Record<UiQuality, number> = {
  unset: 0,
  bad: 1,
  ok: 2,
  great: 3,
}

export const UI_QUALITY_TO_PROTO: Record<UiQuality, number> = {
  unset: 0,
  bad: 1,
  ok: 2,
  great: 3,
}

export const PROTO_QUALITY_TO_STYLE: Record<number, string> = {
  1: "sketch",
  2: "standard",
  3: "premium",
}

export const UI_QUALITY_TO_STYLE: Record<UiQuality, string> = {
  unset: "standard",
  bad: "sketch",
  ok: "standard",
  great: "premium",
}

export const QUALITY_LABEL_KEYS: Record<UiQuality, string> = {
  unset: "qualityUnset",
  bad: "qualityBad",
  ok: "qualityOk",
  great: "qualityGreat",
}

export const FRAME_ACCENTS = [
  "from-indigo-500/70 to-sky-400/80",
  "from-purple-500/70 to-rose-400/80",
  "from-emerald-500/70 to-teal-400/80",
  "from-amber-500/70 to-orange-400/80",
]

export const EXPORT_FORMAT_TO_ENUM: Record<string, number> = {
  pdf: 1,
  zip: 2,
  png: 3,
}

export const EXPORT_SCOPE_TO_ENUM: Record<string, number> = {
  task: 1,
  scene: 2,
  selected: 3,
}
