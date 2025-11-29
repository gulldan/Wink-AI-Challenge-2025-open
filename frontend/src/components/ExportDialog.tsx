import { useEffect, useMemo, useState } from "react"
import { Dialog, DialogFooter, DialogHeader, DialogTitle } from "@/components/ui/dialog"
import { Button } from "@/components/ui/button"
import { Label } from "@/components/ui/label"
import { Slider } from "@/components/ui/slider"
import { RadioGroup, RadioGroupItem } from "@/components/ui/radio-group"
import { ResponsiveDialogContent } from "@/components/ui/responsive-dialog"
import { useLanguage } from "@/contexts/LanguageContext"
import type { UiExportJob, UiExportStatus } from "@/api/transformers"
import { Download, FileText, Share2 } from "lucide-react"
import { QUALITY_LABEL_KEYS } from "@/features/scene-preview"

interface ExportDialogProps {
  open: boolean
  onOpenChange: (open: boolean) => void
  onSubmit: (values: {
    format: "pdf" | "zip"
    scope: "scene" | "selected"
    quality: number
  }) => Promise<void> | void
  availableScopes?: ("scene" | "selected")[]
  isSubmitting?: boolean
  initialFormat?: ExportFormat
  jobs: UiExportJob[]
  onDownload: (job: UiExportJob) => void
  onCopyLink: (url: string) => void
  onOpenPdf: (job: UiExportJob) => void
  downloadingJobId?: string | null
}

type ExportFormat = "pdf" | "zip"
type ExportScope = "scene" | "selected"

export const ExportDialog = ({
  open,
  onOpenChange,
  onSubmit,
  availableScopes = ["scene"],
  isSubmitting = false,
  initialFormat = "pdf",
  jobs,
  onDownload,
  onCopyLink,
  onOpenPdf,
  downloadingJobId,
}: ExportDialogProps) => {
  const { t } = useLanguage()
  const [format, setFormat] = useState<ExportFormat>(initialFormat)
  const [scope, setScope] = useState<ExportScope>(
    availableScopes.includes("scene") ? "scene" : (availableScopes[0] ?? "scene"),
  )
  const [quality, setQuality] = useState([80])
  const [pending, setPending] = useState(false)
  const [sizeMap, setSizeMap] = useState<Record<string, number>>({})

  const disabledScopes = useMemo(() => {
    const allowed = new Set(availableScopes)
    return {
      scene: !allowed.has("scene"),
      selected: !allowed.has("selected"),
    }
  }, [availableScopes])

  useEffect(() => {
    if (!open) {
      setFormat(initialFormat)
      setScope(availableScopes.includes("scene") ? "scene" : (availableScopes[0] ?? "scene"))
      setQuality([80])
      setPending(false)
    }
  }, [open, availableScopes, initialFormat])

  useEffect(() => {
    if (typeof window === "undefined") return
    const controller = new AbortController()
    jobs.forEach((job) => {
      if (job.status !== "succeeded" || !job.artifactUrl) return
      if (sizeMap[job.id]) return
      void fetch(job.artifactUrl, { method: "HEAD", signal: controller.signal })
        .then((response) => {
          const contentLength = response.headers.get("content-length")
          const parsed = contentLength ? Number.parseInt(contentLength, 10) : NaN
          if (Number.isFinite(parsed) && parsed > 0) {
            setSizeMap((prev) => ({ ...prev, [job.id]: parsed }))
          }
        })
        .catch(() => {
          /* ignore network errors */
        })
    })
    return () => controller.abort()
  }, [jobs, sizeMap])

  const latestJob = jobs[0]

  const statusLabels: Record<UiExportStatus, string> = useMemo(
    () => ({
      pending: t("exportStatusPending"),
      running: t("exportStatusRunning"),
      succeeded: t("exportStatusSucceeded"),
      failed: t("exportStatusFailed"),
      expired: t("exportStatusExpired"),
    }),
    [t],
  )

  const formatBytes = (bytes?: number) => {
    if (!bytes || bytes <= 0) return "—"
    if (bytes < 1024) return `${bytes} B`
    if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`
    if (bytes < 1024 * 1024 * 1024) return `${(bytes / (1024 * 1024)).toFixed(1)} MB`
    return `${(bytes / (1024 * 1024 * 1024)).toFixed(2)} GB`
  }

  const handleSubmit = async () => {
    if (pending || isSubmitting) return
    setPending(true)
    try {
      await onSubmit({ format, scope, quality: quality[0] })
      onOpenChange(false)
    } finally {
      setPending(false)
    }
  }

  return (
    <Dialog open={open} onOpenChange={onOpenChange}>
      <ResponsiveDialogContent className="h-full">
        <div className="flex h-full flex-col">
          <div className="border-b border-border/60 bg-background/95 px-6 py-4">
            <DialogHeader className="space-y-1 text-left">
              <DialogTitle>{t("exportDialogTitle")}</DialogTitle>
              <p className="text-sm text-muted-foreground">{t("exportSectionSubtitle")}</p>
            </DialogHeader>
          </div>

          <div className="flex-1 overflow-y-auto px-6 py-6">
            <div className="space-y-5">
              <div className="space-y-3">
                <Label className="text-sm font-semibold text-foreground">
                  {t("exportFormatLabel")}
                </Label>
                <div className="grid gap-3 lg:grid-cols-2">
                  {(["pdf", "zip"] as ExportFormat[]).map((option) => (
                    <button
                      key={option}
                      type="button"
                      onClick={() => setFormat(option)}
                      className={`flex flex-col items-start rounded-2xl border px-4 py-3 text-left transition ${
                        format === option
                          ? "border-primary bg-primary/5"
                          : "border-border/60 bg-white"
                      }`}
                    >
                      <span className="text-sm font-semibold text-foreground">
                        {option === "pdf" ? t("exportFormatPdf") : t("exportFormatZip")}
                      </span>
                      <span className="text-xs text-muted-foreground">
                        {option === "pdf"
                          ? t("exportFormatPdfDescription")
                          : t("exportFormatZipDescription")}
                      </span>
                    </button>
                  ))}
                </div>
              </div>
              <div className="space-y-2">
                <Label className="text-sm font-semibold text-foreground">
                  {t("exportScopeLabel")}
                </Label>
                <RadioGroup
                  value={scope}
                  onValueChange={(value) => setScope(value as typeof scope)}
                >
                  <Label className="flex items-center gap-2">
                    <RadioGroupItem value="scene" disabled={disabledScopes.scene} />
                    {t("exportScopeScene")}
                  </Label>
                  <Label className="flex items-center gap-2">
                    <RadioGroupItem value="selected" disabled={disabledScopes.selected} />
                    {t("exportScopeSelected")}
                  </Label>
                </RadioGroup>
              </div>
              <div className="space-y-2">
                <Label className="text-sm font-semibold text-foreground">
                  {t("exportQualityLabel").replace("{{percent}}", `${quality[0]}%`)}
                </Label>
                <Slider value={quality} onValueChange={setQuality} min={50} max={100} step={5} />
              </div>
              {latestJob && (
                <div className="rounded-2xl border border-dashed border-primary/30 bg-primary/5 p-4 text-xs text-muted-foreground">
                  {t("exportLatestSummary")
                    .replace("{{format}}", latestJob.format.toUpperCase())
                    .replace("{{status}}", statusLabels[latestJob.status])}
                </div>
              )}
              {jobs.length > 0 ? (
                <ul className="space-y-3 rounded-2xl border border-border/60 bg-white/80 p-3 text-sm">
                  {jobs.map((job) => (
                    <li
                      key={job.id}
                      className="rounded-2xl border border-border/40 bg-white/90 p-3"
                    >
                      <div className="flex items-center justify-between gap-3">
                        <div>
                          <p className="font-semibold text-foreground">
                            {job.format.toUpperCase()} ·{" "}
                            {job.scope === "scene"
                              ? t("exportScopeScene")
                              : job.scope === "selected"
                                ? t("exportScopeSelected")
                                : t("exportScopeTask")}
                          </p>
                          <p className="text-xs text-muted-foreground">
                            {t("quality")}:{" "}
                            {job.quality === "unset" ? "—" : t(QUALITY_LABEL_KEYS[job.quality])}
                            {" · "}
                            {t("exportJobSizeLabel").replace(
                              "{{size}}",
                              formatBytes(sizeMap[job.id]),
                            )}
                          </p>
                          <p className="text-xs text-muted-foreground">
                            {new Date(job.createdAt).toLocaleString()}
                          </p>
                        </div>
                        <span className="text-xs font-semibold text-muted-foreground">
                          {statusLabels[job.status]}
                        </span>
                      </div>
                      <div className="mt-3 h-1.5 rounded-full bg-border/40">
                        <div
                          className="h-full rounded-full bg-primary transition-all"
                          style={{ width: `${job.progress}%` }}
                        />
                      </div>
                      {job.status === "succeeded" && (
                        <div className="mt-3 flex flex-wrap gap-2 text-xs">
                          <button
                            type="button"
                            onClick={() => onDownload(job)}
                            disabled={downloadingJobId === job.id}
                            className="inline-flex items-center gap-2 rounded-full border border-border/60 px-3 py-1 font-semibold text-muted-foreground transition hover:text-foreground disabled:cursor-not-allowed disabled:opacity-60"
                          >
                            <Download className="h-3.5 w-3.5" strokeWidth={2} />
                            {t("exportDownload")}
                          </button>
                          {job.artifactUrl && (
                            <button
                              type="button"
                              onClick={() => onCopyLink(job.artifactUrl)}
                              className="inline-flex items-center gap-2 rounded-full border border-border/60 px-3 py-1 font-semibold text-muted-foreground transition hover:text-foreground"
                            >
                              <Share2 className="h-3.5 w-3.5" strokeWidth={2} />
                              {t("copyShareLink")}
                            </button>
                          )}
                          {job.format === "pdf" && (
                            <button
                              type="button"
                              onClick={() => onOpenPdf(job)}
                              className="inline-flex items-center gap-2 rounded-full border border-border/60 px-3 py-1 font-semibold text-muted-foreground transition hover:text-foreground"
                            >
                              <FileText className="h-3.5 w-3.5" strokeWidth={2} />
                              {t("exportOpenPdf")}
                            </button>
                          )}
                        </div>
                      )}
                      {job.status === "failed" && job.error && (
                        <p className="mt-2 text-xs text-red-500">{job.error}</p>
                      )}
                    </li>
                  ))}
                </ul>
              ) : (
                <div className="rounded-2xl border border-dashed border-border/60 bg-slate-50/70 p-4 text-sm text-muted-foreground">
                  {t("exportEmptyState")}
                </div>
              )}
            </div>
          </div>

          <div className="border-t border-border/60 bg-background/95 px-6 py-4">
            <DialogFooter className="gap-3 sm:flex-row sm:justify-end">
              <Button variant="outline" onClick={() => onOpenChange(false)}>
                {t("cancel")}
              </Button>
              <Button onClick={handleSubmit} disabled={pending || isSubmitting}>
                {pending || isSubmitting ? t("exportCreating") : t("exportSubmit")}
              </Button>
            </DialogFooter>
          </div>
        </div>
      </ResponsiveDialogContent>
    </Dialog>
  )
}

export default ExportDialog
