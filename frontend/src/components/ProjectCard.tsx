import { Badge } from "@/components/ui/badge"
import { Progress } from "@/components/ui/progress"
import { FileText, Play, ShieldAlert, Upload } from "lucide-react"
import { useNavigate } from "react-router-dom"
import { useLanguage } from "@/contexts/LanguageContext"
import type { UiStatus } from "@/api/transformers"
import { ProjectActionsMenu } from "@/components/ProjectActionsMenu"

interface ProjectCardProps {
  project: {
    id: string
    filename: string
    status: UiStatus
    sceneCount: number
    generationCount: number
    duplicateWarning?: string | null
  }
  onDelete: () => Promise<void> | void
}

const statusMeta: Record<UiStatus, { icon: JSX.Element; className: string }> = {
  unknown: {
    icon: <FileText className="h-4 w-4" strokeWidth={2} />,
    className: "bg-slate-200 text-slate-800",
  },
  uploaded: {
    icon: <Upload className="h-4 w-4" strokeWidth={2} />,
    className: "bg-amber-100 text-amber-900",
  },
  parsed: {
    icon: <FileText className="h-4 w-4" strokeWidth={2} />,
    className: "bg-blue-100 text-blue-900",
  },
  ready: {
    icon: <Play className="h-4 w-4" strokeWidth={2} />,
    className: "bg-emerald-100 text-emerald-900",
  },
}

export const ProjectCard = ({ project, onDelete }: ProjectCardProps) => {
  const navigate = useNavigate()
  const { t } = useLanguage()

  const handleClick = () => {
    navigate(`/project/${project.id}`)
  }

  const plannedFrames = Math.max(project.sceneCount * 3, 1)
  const progressValue = Math.min(100, Math.round((project.generationCount / plannedFrames) * 100))
  const meta = statusMeta[project.status]

  return (
    <button
      type="button"
      onClick={handleClick}
      className="group flex h-full flex-col gap-5 overflow-hidden rounded-xl border border-border/40 bg-white p-6 text-left shadow-sm transition-transform hover:-translate-y-1 focus-visible:-translate-y-1 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-primary/20 focus-visible:ring-offset-2"
    >
      <div className="flex items-center justify-between gap-3">
        <div className="flex items-center gap-2">
          <Badge
            className={`flex items-center gap-2 rounded-full px-3 py-1 text-xs font-medium ${meta.className}`}
          >
            {meta.icon}
            {t(project.status)}
          </Badge>
        </div>
        <div className="flex items-center gap-2">
          <span className="text-xs text-muted-foreground">
            {progressValue}% {t("sceneGenerations")}
          </span>
          <ProjectActionsMenu
            project={{ id: project.id, filename: project.filename }}
            onDelete={onDelete}
            duplicateWarning={project.duplicateWarning ?? null}
          />
        </div>
      </div>

      {project.duplicateWarning && (
        <div className="flex items-center gap-1 text-xs text-amber-700">
          <ShieldAlert className="h-3.5 w-3.5" strokeWidth={2} />
          <span>{project.duplicateWarning}</span>
        </div>
      )}

      <div className="flex-1 space-y-4">
        <h3 className="text-lg font-semibold leading-snug text-foreground line-clamp-2">
          {project.filename}
        </h3>
        <p className="text-sm text-muted-foreground">{t("sceneListDescription")}</p>
        <div className="space-y-2">
          <Progress value={progressValue} />
          <div className="flex justify-between text-xs text-muted-foreground">
            <span>
              {t("scenes")}: {project.sceneCount}
            </span>
            <span>
              {t("storyboards")}: {project.generationCount}
            </span>
          </div>
        </div>
        <div className="grid grid-cols-2 gap-3 text-sm text-muted-foreground">
          <div className="rounded-xl bg-slate-900/5 p-3">
            <div className="flex items-center gap-2 font-medium text-foreground">
              <FileText className="h-4 w-4" strokeWidth={2} />
              {t("scenes")}
            </div>
            <p className="mt-1 text-2xl font-semibold text-foreground">{project.sceneCount}</p>
          </div>
          <div className="rounded-xl bg-slate-900/5 p-3">
            <div className="flex items-center gap-2 font-medium text-foreground">
              <Play className="h-4 w-4" strokeWidth={2} />
              {t("storyboards")}
            </div>
            <p className="mt-1 text-2xl font-semibold text-foreground">{project.generationCount}</p>
          </div>
        </div>
      </div>
    </button>
  )
}
