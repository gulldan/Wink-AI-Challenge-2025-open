import { FRAME_ACCENTS } from "./constants"

export const getFrameAccent = (index: number): string => {
  return FRAME_ACCENTS[index % FRAME_ACCENTS.length]
}

export const qualityPercentToLevel = (percent: number): number => {
  if (percent >= 90) return 3
  if (percent >= 70) return 2
  return 1
}

export const describeAuditEvent = (
  event: {
    characters?: string[]
    locations?: string[]
    props?: string[]
    tone?: string
    visualStyle?: string
    timeOfDay?: string
    shotDuration?: number
  },
  t: (key: string) => string,
): string => {
  const segments: string[] = []

  if (event.characters && event.characters.length > 0) {
    segments.push(`${t("entityCharacters")}: ${event.characters.join(", ")}`)
  }
  if (event.locations && event.locations.length > 0) {
    segments.push(`${t("entityLocations")}: ${event.locations.join(", ")}`)
  }
  if (event.props && event.props.length > 0) {
    segments.push(`${t("entityProps")}: ${event.props.join(", ")}`)
  }
  if (event.tone) {
    segments.push(`${t("entityTone")}: ${event.tone}`)
  }
  if (event.visualStyle) {
    segments.push(`${t("entityVisualStyle")}: ${event.visualStyle}`)
  }
  if (event.timeOfDay) {
    segments.push(`${t("entityTimeOfDay")}: ${event.timeOfDay}`)
  }
  if (typeof event.shotDuration === "number" && event.shotDuration > 0) {
    segments.push(`${t("shotDurationLabel")}: ${event.shotDuration}s`)
  }

  return segments.length > 0 ? segments.join(" · ") : t("auditEmptySummary")
}
