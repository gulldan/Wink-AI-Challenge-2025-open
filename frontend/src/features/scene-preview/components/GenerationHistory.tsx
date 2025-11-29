import type { UiGeneration, UiQuality } from "@/api/transformers"

export interface HistoryEntry {
  id: string
  label: string
  status: "done" | "running"
  generation: UiGeneration | null
  params?: {
    seed?: number
    guidance?: number
    negativePrompt?: string
  }
  progressPercent?: number
  totalShots?: number
  completedShots?: number
}

export interface GenerationHistoryProps {
  entries: HistoryEntry[]
  onRepeat: (quality: UiQuality) => void
  t: (key: string) => string
}

export const GenerationHistory = ({ entries, onRepeat, t }: GenerationHistoryProps) => {
  return (
    <div className="rounded-2xl border border-border/60 bg-white p-5 shadow-sm">
      <div className="flex flex-col gap-1">
        <h2 className="text-sm font-semibold uppercase tracking-[0.3em] text-muted-foreground">
          {t("historyTitle")}
        </h2>
        <p className="text-xs text-muted-foreground">{t("historySubtitle")}</p>
      </div>
      <ol className="mt-4 space-y-3">
        {entries.map((entry) => (
          <li
            key={entry.id}
            className="flex items-start justify-between rounded-2xl border border-border/60 bg-white/90 px-3 py-2 text-sm"
          >
            <div className="flex-1">
              <p className="font-semibold text-foreground">{entry.label}</p>
              <p className="text-xs text-muted-foreground">
                {entry.status === "done" ? t("historyStatusDone") : t("historyStatusRunning")}
              </p>
              {entry.params ? (
                <div className="mt-1 space-y-1 text-[0.65rem] text-muted-foreground">
                  <p>
                    {t("historySeedLabel")}:{" "}
                    {entry.params.seed !== undefined ? entry.params.seed : t("historySeedRandom")}
                    {" • "}
                    {t("historyGuidanceLabel")}:{" "}
                    {entry.params.guidance !== undefined ? entry.params.guidance : "—"}
                  </p>
                  {entry.params.negativePrompt ? (
                    <p className="line-clamp-2">
                      {t("historyNegativePromptLabel")}: {entry.params.negativePrompt}
                    </p>
                  ) : null}
                </div>
              ) : null}
              {entry.status === "running" && entry.progressPercent !== undefined ? (
                <div className="mt-2 space-y-1">
                  <p className="text-[0.65rem] text-muted-foreground">
                    {t("historyShotsProgress")
                      .replace("{{current}}", String(entry.completedShots ?? 0))
                      .replace("{{total}}", String(entry.totalShots ?? 0))
                      .replace("{{percent}}", String(Math.round(entry.progressPercent)))}
                  </p>
                  <div className="h-1.5 w-full overflow-hidden rounded-full bg-slate-100">
                    <div
                      className="h-full rounded-full bg-primary transition-all"
                      style={{ width: `${Math.round(entry.progressPercent)}%` }}
                    />
                  </div>
                </div>
              ) : null}
            </div>
            <div className="ml-3">
              {entry.status === "done" && entry.generation ? (
                <button
                  type="button"
                  onClick={() => entry.generation && onRepeat(entry.generation.quality)}
                  className="text-xs font-semibold text-primary transition hover:text-primary/80"
                >
                  {t("historyRepeat")}
                </button>
              ) : (
                <span className="text-xs text-muted-foreground">{t("historyInProgress")}</span>
              )}
            </div>
          </li>
        ))}
      </ol>
    </div>
  )
}
