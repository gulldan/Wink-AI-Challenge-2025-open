import { useLanguage } from "@/contexts/LanguageContext"
import type { UiGeneration } from "@/api/transformers"
import type { QualityOption } from "../types"
import { FIDELITY_TO_UI_QUALITY } from "../utils"

interface QualityBadgesProps {
  options: QualityOption[]
  generationsByQuality: Record<string, UiGeneration[]>
  pendingStyle: string | null
  isRequesting: boolean
}

export const QualityBadges = ({
  options,
  generationsByQuality,
  pendingStyle,
  isRequesting,
}: QualityBadgesProps) => {
  const { t } = useLanguage()

  return (
    <div className="mt-4 flex flex-wrap gap-2 text-xs">
      {options.map((option) => {
        const qualityKey = FIDELITY_TO_UI_QUALITY[option.id] ?? "ok"
        const readyCount = generationsByQuality[qualityKey]?.length ?? 0
        const isStylePending = pendingStyle === option.id && isRequesting
        const isReady = readyCount > 0

        return (
          <div
            key={option.id}
            className={`flex items-center gap-2 rounded-lg border px-3 py-2 ${
              isReady
                ? "border-emerald-200 bg-emerald-50"
                : isStylePending
                  ? "border-amber-200 bg-amber-50"
                  : "border-border/60 bg-white"
            }`}
          >
            <span className="font-medium text-foreground">{option.label}</span>
            <span className="text-muted-foreground">·</span>
            <span className="text-muted-foreground">
              {isReady
                ? `${readyCount} ${t("sceneGenerations").toLowerCase()}`
                : isStylePending
                  ? t("stylePending")
                  : t("styleNotGenerated")}
            </span>
          </div>
        )
      })}
    </div>
  )
}
