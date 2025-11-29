import { Camera, Edit3, MoreHorizontal, Plus, RefreshCw, Sparkles, Trash2 } from "lucide-react"
import type { UiShot } from "@/api/transformers"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"

export interface ShotTimelineProps {
  shots: UiShot[]
  selectedId: string
  onSelect: (shotId: string) => void
  selectedShotIds: string[]
  onToggleSelection: (shotId: string) => void
  onClearSelection?: () => void
  onCreateShot: () => void
  onEdit: (shotId: string) => void
  onDelete: (shotId: string) => void
  onRegenerate?: (shotId: string) => void
  shotProgress?: Record<string, number>
  activeShotIds?: Set<string>
  customShotIds?: Set<string>
  pendingRegenerationId?: string | null
  pendingDeleteId?: string | null
  disableCreate?: boolean
  t: (key: string) => string
}

export const ShotTimeline = ({
  shots,
  selectedId,
  onSelect,
  selectedShotIds,
  onToggleSelection,
  onClearSelection,
  onCreateShot,
  onEdit,
  onDelete,
  onRegenerate,
  shotProgress,
  activeShotIds,
  customShotIds,
  pendingRegenerationId,
  pendingDeleteId,
  disableCreate = false,
  t,
}: ShotTimelineProps) => {
  const selectionCount = selectedShotIds.length
  const selectionLabel = t("selectedShotsLabel")?.replace("{{count}}", String(selectionCount))

  return (
    <article className="flex h-[min(85vh,720px)] flex-col rounded-2xl border border-border/60 bg-white p-4 shadow-sm">
      <div className="flex flex-wrap items-center justify-between gap-3">
        <div>
          <h2 className="text-sm font-medium uppercase tracking-[0.3em] text-muted-foreground">
            {t("textTimeline")}
          </h2>
          <p className="text-xs text-muted-foreground">{t("timelineDescription")}</p>
        </div>
        <div className="flex flex-wrap items-center gap-2 text-xs font-semibold">
          <div className="inline-flex items-center gap-2 rounded-full bg-slate-900/5 px-4 py-1.5 text-muted-foreground">
            {t("frames")}: {shots.length}
          </div>
          <button
            type="button"
            onClick={onCreateShot}
            disabled={disableCreate}
            className="inline-flex items-center gap-1 rounded-full border border-border/60 px-4 py-1.5 text-foreground transition hover:border-primary/60 hover:text-primary disabled:cursor-not-allowed disabled:opacity-60"
          >
            <Plus className="h-3.5 w-3.5" strokeWidth={2} />
            {t("shotTimelineAddButton")}
          </button>
          {selectionCount > 0 && (
            <div className="inline-flex items-center gap-2 rounded-full bg-primary/10 px-3 py-1 text-primary">
              {selectionLabel}
              {onClearSelection && (
                <button
                  type="button"
                  onClick={onClearSelection}
                  className="text-xs font-semibold text-primary underline-offset-2 hover:underline"
                >
                  {t("clearSelection")}
                </button>
              )}
            </div>
          )}
        </div>
      </div>

      <div className="mt-4 flex flex-1 overflow-hidden">
        {shots.length === 0 ? (
          <div className="flex flex-1 items-center justify-center rounded-2xl border border-dashed border-border/70 bg-white/80 p-6 text-sm text-muted-foreground">
            {t("noShotsYet")}
          </div>
        ) : (
          <ol className="flex flex-1 flex-col space-y-3 overflow-y-auto pr-1">
            {shots.map((shot, index) => {
              const isActive = shot.id === selectedId
              const isSelected = selectedShotIds.includes(shot.id)
              const progressValue = shotProgress?.[shot.id]
              const isTargeted = activeShotIds?.has(shot.id) ?? false
              const isCustom = customShotIds?.has(shot.id) ?? false
              const isRegenerating = pendingRegenerationId === shot.id
              const isDeleting = pendingDeleteId === shot.id
              const canDelete = isCustom
              return (
                <li key={shot.id}>
                  <button
                    type="button"
                    onClick={() => onSelect(shot.id)}
                    className={`flex w-full flex-col gap-3 rounded-2xl border px-4 py-3 text-left transition ${
                      isActive
                        ? "border-primary bg-primary/5 shadow-sm"
                        : "border-border/60 bg-white"
                    }`}
                  >
                    <div className="flex items-start justify-between gap-3">
                      <div className="flex flex-wrap items-center gap-2 text-xs font-semibold uppercase tracking-wide text-muted-foreground">
                        <span>
                          {t("shotLabel")} #{index + 1}
                        </span>
                        <input
                          type="checkbox"
                          checked={isSelected}
                          onChange={(event) => {
                            event.stopPropagation()
                            onToggleSelection(shot.id)
                          }}
                          aria-label={`${t("shotLabel")} #${index + 1}`}
                          className="h-3.5 w-3.5 rounded border border-border checked:bg-primary checked:text-primary-foreground"
                        />
                        {shot.camera && (
                          <span className="inline-flex items-center gap-1 text-[0.65rem]">
                            <Camera className="h-3 w-3" strokeWidth={2} />
                            {shot.camera}
                          </span>
                        )}
                        {isCustom && (
                          <span className="inline-flex items-center gap-1 rounded-full bg-primary/10 px-2 py-0.5 text-[0.6rem] font-semibold text-primary">
                            <Sparkles className="h-3 w-3" strokeWidth={2} />
                            {t("customFrameBadge")}
                          </span>
                        )}
                      </div>
                      <DropdownMenu>
                        <DropdownMenuTrigger
                          className="rounded-full border border-border/60 p-1 text-muted-foreground transition hover:text-foreground"
                          onClick={(event) => event.stopPropagation()}
                        >
                          <MoreHorizontal className="h-4 w-4" strokeWidth={2} />
                        </DropdownMenuTrigger>
                        <DropdownMenuContent align="end">
                          <DropdownMenuItem
                            onClick={(event) => {
                              event.stopPropagation()
                              onEdit(shot.id)
                            }}
                          >
                            <Edit3 className="mr-2 h-4 w-4" strokeWidth={2} />
                            {t("editShot")}
                          </DropdownMenuItem>
                          {onRegenerate && (
                            <DropdownMenuItem
                              disabled={isRegenerating || isDeleting}
                              onClick={(event) => {
                                event.stopPropagation()
                                onRegenerate(shot.id)
                              }}
                            >
                              <RefreshCw className="mr-2 h-4 w-4" strokeWidth={2} />
                              {isRegenerating ? t("regeneratingLabel") : t("regenerate")}
                            </DropdownMenuItem>
                          )}
                          {canDelete && (
                            <DropdownMenuItem
                              className="text-red-600 focus:text-red-600"
                              disabled={isDeleting}
                              onClick={(event) => {
                                event.stopPropagation()
                                onDelete(shot.id)
                              }}
                            >
                              <Trash2 className="mr-2 h-4 w-4" strokeWidth={2} />
                              {t("deleteFrame")}
                            </DropdownMenuItem>
                          )}
                        </DropdownMenuContent>
                      </DropdownMenu>
                    </div>
                    <div className="space-y-1">
                      <p
                        className={`text-sm ${
                          isActive ? "font-semibold text-foreground" : "text-muted-foreground"
                        } line-clamp-3`}
                      >
                        {shot.description}
                      </p>
                      <p className="text-xs text-muted-foreground line-clamp-2">{shot.action}</p>
                      {shot.notes && (
                        <p className="text-xs text-muted-foreground line-clamp-2">{shot.notes}</p>
                      )}
                    </div>
                    {isTargeted && (
                      <div className="space-y-1">
                        <div className="flex items-center justify-between text-[0.65rem] text-muted-foreground">
                          <span>{t("shotTimelineGenerating")}</span>
                          <span>{Math.round(progressValue ?? 0)}%</span>
                        </div>
                        <div className="h-1.5 w-full overflow-hidden rounded-full bg-slate-100">
                          <div
                            className="h-full rounded-full bg-primary transition-all"
                            style={{ width: `${Math.max(0, Math.min(100, progressValue ?? 0))}%` }}
                          />
                        </div>
                      </div>
                    )}
                  </button>
                </li>
              )
            })}
          </ol>
        )}
      </div>
    </article>
  )
}
