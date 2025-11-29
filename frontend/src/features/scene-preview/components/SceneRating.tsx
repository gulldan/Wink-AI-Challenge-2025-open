import type { UiQuality } from "@/api/transformers"
import { QUALITY_LABEL_KEYS } from "../utils/constants"

export interface SceneRatingProps {
  currentQuality?: UiQuality
  onRate: (quality: UiQuality) => void
  isPending: boolean
  t: (key: string) => string
}

export const SceneRating = ({ currentQuality, onRate, isPending, t }: SceneRatingProps) => {
  const qualityOptions: UiQuality[] = ["bad", "ok", "great"]

  return (
    <div className="rounded-xl border border-border/60 bg-white p-4">
      <div className="flex flex-wrap items-center justify-between gap-2">
        <div>
          <h3 className="text-sm font-semibold uppercase tracking-[0.3em] text-muted-foreground">
            {t("rateSceneTitle")}
          </h3>
          <p className="text-xs text-muted-foreground">{t("rateSceneHint")}</p>
        </div>
        {isPending ? (
          <span className="text-xs text-muted-foreground">{t("rateSceneSaving")}</span>
        ) : null}
      </div>
      <div className="mt-3 flex flex-wrap gap-2">
        {qualityOptions.map((qualityOption) => {
          const isActive = currentQuality === qualityOption
          return (
            <button
              key={qualityOption}
              type="button"
              onClick={() => onRate(qualityOption)}
              disabled={isPending}
              className={`rounded-full px-4 py-2 text-sm font-medium transition ${
                isActive
                  ? "bg-primary text-primary-foreground"
                  : "border border-border/60 bg-white text-foreground hover:border-primary/50"
              }`}
            >
              {t(QUALITY_LABEL_KEYS[qualityOption])}
            </button>
          )
        })}
      </div>
    </div>
  )
}
