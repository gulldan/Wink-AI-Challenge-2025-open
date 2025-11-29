import { Clock } from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"
import type { UiTask } from "@/api/transformers"

interface ProjectHeaderProps {
  task: UiTask | null
  sceneCount: number
  hasSelectedScene: boolean
}

export const ProjectHeader = ({ task, sceneCount, hasSelectedScene }: ProjectHeaderProps) => {
  const { t } = useLanguage()

  return (
    <section className="rounded-2xl border border-border/60 bg-white p-8 shadow-sm">
      <div className="flex flex-wrap items-start justify-between gap-6">
        <div className="space-y-3">
          <h1 className="text-3xl font-semibold text-foreground md:text-4xl">
            {task?.filename ?? t("untitled")}
          </h1>
          <p className="max-w-xl text-sm text-muted-foreground">
            {t("projectOverviewDescription")}
          </p>
        </div>
        <div className="flex flex-col gap-3 rounded-xl bg-slate-50 p-4 text-sm text-muted-foreground">
          <div className="flex items-center gap-2 text-foreground">
            <Clock className="h-4 w-4" strokeWidth={2} />
            {t("statusLabel")}: {task?.status ? t(task.status) : t("unknown")}
          </div>
          <div className="grid grid-cols-2 gap-3 text-sm">
            <div className="rounded-xl bg-white p-3 shadow-sm">
              <div className="text-xs uppercase tracking-wide text-muted-foreground">
                {t("scenes")}
              </div>
              <div className="mt-1 text-2xl font-semibold text-foreground">{sceneCount}</div>
            </div>
            <div className="rounded-xl bg-white p-3 shadow-sm">
              <div className="text-xs uppercase tracking-wide text-muted-foreground">
                {t("selected")}
              </div>
              <div className="mt-1 text-2xl font-semibold text-foreground">
                {hasSelectedScene ? "1" : "0"}
              </div>
            </div>
          </div>
        </div>
      </div>
    </section>
  )
}
