import { useMemo } from "react"
import { useLanguage } from "@/contexts/LanguageContext"
import type { QualityOption } from "../types"

export const useStyleOptions = () => {
  const { t } = useLanguage()

  return useMemo<QualityOption[]>(
    () => [
      {
        id: "sketch",
        label: t("sketch"),
        description: t("styleSketchDesc"),
        eta: t("styleEtaFast"),
      },
      {
        id: "standard",
        label: t("standard"),
        description: t("styleStandardDesc"),
        eta: t("styleEtaBalanced"),
      },
      {
        id: "premium",
        label: t("premium"),
        description: t("stylePremiumDesc"),
        eta: t("styleEtaQuality"),
      },
    ],
    [t],
  )
}
