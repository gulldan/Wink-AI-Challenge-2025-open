import { useEffect, useState } from "react"
import { Button } from "@/components/ui/button"
import { Badge } from "@/components/ui/badge"
import { Check, Clapperboard, Edit3, Eye, Sparkles, Loader2 } from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"
import type { UiQuality, UiScene } from "@/api/transformers"

export type SceneCardStatus = "parsing" | "awaiting" | "generating" | "ready" | "unknown"

interface SceneCardProps {
  scene: UiScene
  index: number
  isSelected: boolean
  onSelect: (sceneId: string) => void
  onGenerate: (sceneId: string, quality: UiQuality) => void
  onRequestStoryboard: (sceneId: string) => void
  onView: (sceneId: string) => void
  onEditEntities: (sceneId: string) => void
  generationCount: number
  status: SceneCardStatus
  hasShots: boolean
  isStoryboardGenerating?: boolean
  isImageGenerating?: boolean
}

const qualityOrder: UiQuality[] = ["bad", "ok", "great"]
const PLACEHOLDER_VALUES = new Set(["neutral", "storyboard", "day", "default", ""])

const statusStyleMap: Record<
  SceneCardProps["status"],
  { labelKey: string; className: string; dot: string }
> = {
  parsing: {
    labelKey: "sceneStatusParsing",
    className: "bg-amber-100 text-amber-900",
    dot: "bg-amber-500",
  },
  awaiting: {
    labelKey: "sceneStatusAwaiting",
    className: "bg-blue-100 text-blue-900",
    dot: "bg-blue-500",
  },
  generating: {
    labelKey: "sceneStatusGenerating",
    className: "bg-primary/10 text-primary",
    dot: "bg-primary",
  },
  ready: {
    labelKey: "sceneStatusReady",
    className: "bg-emerald-100 text-emerald-900",
    dot: "bg-emerald-500",
  },
  unknown: {
    labelKey: "sceneStatusUnknown",
    className: "bg-muted text-muted-foreground",
    dot: "bg-muted-foreground",
  },
}

export const SceneCard = ({
  scene,
  index,
  isSelected,
  onSelect,
  onGenerate,
  onRequestStoryboard,
  onView,
  onEditEntities,
  generationCount,
  status,
  hasShots,
  isStoryboardGenerating = false,
  isImageGenerating = false,
}: SceneCardProps) => {
  const { t } = useLanguage()
  const [quality, setQuality] = useState<UiQuality>(() =>
    scene.quality === "unset" ? "ok" : scene.quality,
  )
  const maxEntitiesToShow = 3

  const isMeaningful = (value?: string) => {
    if (!value) return false
    const normalized = value.trim().toLowerCase()
    return normalized.length > 0 && !PLACEHOLDER_VALUES.has(normalized)
  }

  const toneValue = isMeaningful(scene.tone) ? scene.tone : ""
  const styleValue = isMeaningful(scene.visualStyle) ? scene.visualStyle : ""
  const daytimeValue = isMeaningful(scene.timeOfDay) ? scene.timeOfDay : ""

  useEffect(() => {
    setQuality(scene.quality === "unset" ? "ok" : scene.quality)
  }, [scene.quality])

  const handleGenerate = () => {
    onGenerate(scene.id, quality)
  }

  const renderEntityChips = (items: string[]) => {
    const visible = items.slice(0, maxEntitiesToShow)
    const remaining = items.length - visible.length
    return (
      <div className="flex flex-wrap gap-1.5">
        {visible.map((item) => (
          <Badge key={item} variant="secondary" className="text-[0.65rem] font-medium">
            {item}
          </Badge>
        ))}
        {remaining > 0 && (
          <Badge variant="outline" className="text-[0.65rem] font-semibold text-muted-foreground">
            +{remaining}
          </Badge>
        )}
      </div>
    )
  }

  return (
    <article className="flex h-full flex-col gap-4 rounded-lg border border-border bg-white p-5 shadow-sm">
      <header className="flex items-start justify-between gap-3">
        <div className="flex items-center gap-2 text-sm text-muted-foreground">
          <span className="inline-flex h-7 min-w-[2rem] items-center justify-center rounded-full bg-muted px-3 font-medium">
            #{index + 1}
          </span>
          <span className="font-medium">{scene.title}</span>
        </div>
        <div className="flex flex-col items-end gap-2">
          <span
            className={`inline-flex items-center gap-1 rounded-full px-3 py-1 text-xs font-medium ${statusStyleMap[status].className}`}
          >
            <span className={`h-1.5 w-1.5 rounded-full ${statusStyleMap[status].dot}`} />
            {t(statusStyleMap[status].labelKey)}
          </span>
          {isSelected && (
            <span className="inline-flex items-center gap-1 rounded-full bg-primary/10 px-3 py-1 text-xs font-medium text-primary">
              <Check className="h-3.5 w-3.5" strokeWidth={2} />
              {t("selected")}
            </span>
          )}
        </div>
      </header>

      <p className="text-sm text-muted-foreground line-clamp-3">{scene.text}</p>

      <div className="space-y-3 text-xs text-muted-foreground">
        {scene.characters.length > 0 && (
          <div className="space-y-1">
            <p className="font-semibold uppercase tracking-wide text-[0.65rem]">
              {t("entityCharacters")}
            </p>
            {renderEntityChips(scene.characters)}
          </div>
        )}
        {scene.locations.length > 0 && (
          <div className="space-y-1">
            <p className="font-semibold uppercase tracking-wide text-[0.65rem]">
              {t("entityLocations")}
            </p>
            {renderEntityChips(scene.locations)}
          </div>
        )}
        {scene.props.length > 0 && (
          <div className="space-y-1">
            <p className="font-semibold uppercase tracking-wide text-[0.65rem]">
              {t("entityProps")}
            </p>
            {renderEntityChips(scene.props)}
          </div>
        )}
        {(toneValue || styleValue || daytimeValue) && (
          <div className="flex flex-wrap gap-2">
            {toneValue && (
              <Badge variant="outline" className="text-[0.65rem]">
                {toneValue}
              </Badge>
            )}
            {styleValue && (
              <Badge variant="outline" className="text-[0.65rem]">
                {styleValue}
              </Badge>
            )}
            {daytimeValue && (
              <Badge variant="outline" className="text-[0.65rem]">
                {daytimeValue}
              </Badge>
            )}
          </div>
        )}
      </div>

      <div className="flex flex-wrap items-center justify-between gap-3 text-sm text-muted-foreground">
        <div className="inline-flex items-center gap-1 text-foreground">
          <Clapperboard className="h-4 w-4" strokeWidth={2} />
          {t("shotsLabel")}: {scene.shots.length}
        </div>
        <div className="inline-flex items-center gap-1">
          <Sparkles className="h-4 w-4" strokeWidth={2} />
          {t("sceneGenerations")}: {generationCount}
        </div>
      </div>

      <div className="mt-auto flex flex-col gap-3">
        <div className="flex flex-wrap items-center gap-3">
          <button
            type="button"
            onClick={() => onView(scene.id)}
            className="inline-flex items-center gap-1 rounded-md border border-border px-3 py-2 text-sm font-medium text-foreground transition-colors hover:border-primary"
          >
            <Eye className="h-4 w-4" strokeWidth={2} />
            {t("viewScene")}
          </button>
          <button
            type="button"
            onClick={() => onSelect(scene.id)}
            disabled={isSelected}
            className="inline-flex items-center gap-1 rounded-md border border-border px-3 py-2 text-sm font-medium transition-colors hover:border-primary disabled:cursor-not-allowed disabled:opacity-70"
          >
            <Check className="h-4 w-4" strokeWidth={2} />
            {isSelected ? t("selected") : t("selectScene")}
          </button>
        </div>

        <div className="space-y-2 rounded-md border border-dashed border-border/70 p-3">
          {!hasShots ? (
            <>
              <button
                type="button"
                onClick={() => onRequestStoryboard(scene.id)}
                disabled={isStoryboardGenerating}
                className="inline-flex w-full items-center justify-center gap-2 rounded-md border border-slate-900 bg-slate-950 px-4 py-2 text-sm font-medium text-white shadow-sm transition-all duration-200 hover:bg-slate-800 disabled:cursor-not-allowed disabled:opacity-60 disabled:hover:bg-slate-950"
              >
                {isStoryboardGenerating ? (
                  <>
                    <Loader2 className="h-4 w-4 animate-spin" strokeWidth={2} />
                    {t("generating")}
                  </>
                ) : (
                  <>
                    <Clapperboard className="h-4 w-4" strokeWidth={2} />
                    {t("requestStoryboard")}
                  </>
                )}
              </button>
              <p className="text-xs text-muted-foreground">{t("requestStoryboardHint")}</p>
            </>
          ) : (
            <>
              <label className="flex flex-col gap-1 text-sm text-muted-foreground">
                <span className="font-medium text-foreground">{t("generationQualityLabel")}</span>
                <select
                  value={quality}
                  onChange={(event) => setQuality(event.target.value as UiQuality)}
                  className="h-10 rounded-md border border-border bg-white px-3 text-sm text-foreground shadow-sm focus:border-primary focus:outline-none"
                >
                  {qualityOrder.map((option) => (
                    <option key={option} value={option}>
                      {t(`quality${option.charAt(0).toUpperCase()}${option.slice(1)}`)}
                    </option>
                  ))}
                </select>
              </label>
              <button
                type="button"
                onClick={handleGenerate}
                disabled={isImageGenerating}
                className="inline-flex w-full items-center justify-center gap-2 rounded-md bg-gradient-to-r from-primary to-orange-500 px-4 py-2 text-sm font-medium text-white transition-all duration-200 hover:from-primary/90 hover:to-orange-500/90 disabled:cursor-not-allowed disabled:opacity-60 disabled:hover:from-primary"
              >
                {isImageGenerating ? (
                  <>
                    <Loader2 className="h-4 w-4 animate-spin" strokeWidth={2} />
                    {t("generating")}
                  </>
                ) : (
                  <>
                    <Sparkles className="h-4 w-4" strokeWidth={2} />
                    {t("generateFrames")}
                  </>
                )}
              </button>
              <p className="text-xs text-muted-foreground">{t("generateFramesHint")}</p>
            </>
          )}
          <Button
            type="button"
            variant="outline"
            onClick={() => onEditEntities(scene.id)}
            className="w-full"
          >
            <Edit3 className="h-4 w-4" strokeWidth={2} />
            {t("editEntities")}
          </Button>
        </div>
      </div>
    </article>
  )
}
