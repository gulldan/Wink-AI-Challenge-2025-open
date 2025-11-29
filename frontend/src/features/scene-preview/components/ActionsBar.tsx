import { Download, RefreshCw, ScrollText, Sparkles } from "lucide-react"

export interface ActionsBarProps {
  onRegenerate: () => void
  onUseStoryboard: () => void
  onOpenExport: () => void
  onRequestGeneration: () => void
  isRequesting: boolean
  hasGeneration: boolean
  t: (key: string) => string
}

export const ActionsBar = ({
  onRegenerate,
  onUseStoryboard,
  onRequestGeneration,
  onOpenExport,
  isRequesting,
  hasGeneration,
  t,
}: ActionsBarProps) => {
  return (
    <div className="flex flex-wrap gap-3">
      <button
        type="button"
        onClick={onRequestGeneration}
        className="inline-flex items-center justify-center gap-2 rounded-xl border border-border/60 bg-white px-5 py-2.5 text-sm font-medium text-foreground transition hover:border-foreground/60"
      >
        <Sparkles className="h-4 w-4" strokeWidth={2} />
        {t("requestGeneration")}
      </button>
      <button
        type="button"
        onClick={onRegenerate}
        disabled={isRequesting}
        className="inline-flex items-center justify-center gap-2 rounded-xl bg-foreground px-5 py-2.5 text-sm font-medium text-background transition hover:bg-foreground/90 disabled:cursor-not-allowed disabled:opacity-60"
      >
        <RefreshCw className="h-4 w-4" strokeWidth={2} />
        {t("regenerateStoryboard")}
      </button>
      <button
        type="button"
        onClick={onUseStoryboard}
        disabled={!hasGeneration}
        className="inline-flex items-center justify-center gap-2 rounded-xl border border-border/60 bg-white px-5 py-2.5 text-sm font-medium text-foreground transition hover:border-foreground/60 disabled:cursor-not-allowed disabled:opacity-60"
      >
        <ScrollText className="h-4 w-4" strokeWidth={2} />
        {t("useThisStoryboard")}
      </button>
      <button
        type="button"
        onClick={onOpenExport}
        className="inline-flex items-center justify-center gap-2 rounded-xl border border-border/60 bg-white px-4 py-2.5 text-sm font-medium text-foreground transition hover:border-foreground/60"
      >
        <Download className="h-4 w-4" strokeWidth={2} />
      </button>
    </div>
  )
}
