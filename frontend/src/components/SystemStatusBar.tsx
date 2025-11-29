import { useEffect, useMemo, useState } from "react"
import { useQuery } from "@tanstack/react-query"
import { ChevronDown, RefreshCw, Server, Zap } from "lucide-react"
import { cn } from "@/lib/utils"
import { useApi } from "@/contexts/ApiProvider"
import { Button } from "@/components/ui/button"
import { useLanguage } from "@/contexts/LanguageContext"
import { listJobs, getJob } from "@/api"
import { JobStatus, JobType } from "@/api/generated/proto/wink/v1/task_pb"

type Metric = {
  label: string
  value: string
  trend: "up" | "down" | "stable"
}

type AlertItem = {
  id: string
  message: string
  actionLabel: string
}

export const SystemStatusBar = ({ className }: { className?: string }) => {
  const { status, refresh, error, clients } = useApi()
  const { t } = useLanguage()
  const [expanded, setExpanded] = useState(false)
  const [dismissedAlertIds, setDismissedAlertIds] = useState<string[]>([])

  const jobsQuery = useQuery({
    queryKey: ["system-jobs"],
    queryFn: async () => {
      if (!clients) return []
      return listJobs(clients, { limit: 20 })
    },
    enabled: Boolean(clients),
    refetchInterval: 15_000,
  })

  const jobs = jobsQuery.data ?? []

  const counts = useMemo(() => {
    let pending = 0
    let running = 0
    let failed = 0
    let succeeded = 0
    jobs.forEach((job) => {
      switch (job.status) {
        case JobStatus.JOB_STATUS_PENDING:
          pending += 1
          break
        case JobStatus.JOB_STATUS_RUNNING:
          running += 1
          break
        case JobStatus.JOB_STATUS_FAILED:
          failed += 1
          break
        case JobStatus.JOB_STATUS_SUCCEEDED:
          succeeded += 1
          break
        default:
          break
      }
    })
    return { pending, running, failed, succeeded, total: jobs.length }
  }, [jobs])

  const metrics: Metric[] = useMemo(
    () => [
      {
        label: t("systemMetricPending"),
        value: String(counts.pending),
        trend: counts.pending > 0 ? "up" : "stable",
      },
      {
        label: t("systemMetricRunning"),
        value: String(counts.running),
        trend: counts.running > 0 ? "up" : "stable",
      },
      {
        label: t("systemMetricFailed"),
        value: String(counts.failed),
        trend: counts.failed > 0 ? "down" : "stable",
      },
      {
        label: t("systemMetricSucceeded"),
        value: String(counts.succeeded),
        trend: counts.succeeded > 0 ? "stable" : "stable",
      },
      {
        label: t("systemMetricTotal"),
        value: String(counts.total),
        trend: "stable",
      },
    ],
    [counts.failed, counts.pending, counts.running, counts.succeeded, counts.total, t],
  )

  const alerts = useMemo<AlertItem[]>(() => {
    const items: AlertItem[] = []
    if (counts.failed > 0) {
      items.push({
        id: "failed",
        message: t("systemAlertFailed", { count: counts.failed }),
        actionLabel: t("systemStatusRefresh"),
      })
    }
    const queueSize = counts.pending + counts.running
    if (queueSize > 5) {
      items.push({
        id: "queue",
        message: t("systemAlertQueue", { count: queueSize }),
        actionLabel: t("systemStatusRefresh"),
      })
    }
    return items.filter((item) => !dismissedAlertIds.includes(item.id))
  }, [counts.failed, counts.pending, counts.running, dismissedAlertIds, t])

  const countsSignature = useMemo(
    () => `${counts.pending}-${counts.running}-${counts.failed}-${counts.total}`,
    [counts.failed, counts.pending, counts.running, counts.total],
  )

  useEffect(() => {
    if (!countsSignature) return
    setDismissedAlertIds([])
  }, [countsSignature])

  const severity = useMemo(() => {
    if (status === "offline") return "error"
    if (counts.failed > 0 || alerts.length > 0) return "warn"
    return "ok"
  }, [alerts.length, counts.failed, status])

  const highlightedJobId = useMemo(() => {
    const active = jobs.find(
      (job) =>
        job.status === JobStatus.JOB_STATUS_RUNNING || job.status === JobStatus.JOB_STATUS_PENDING,
    )
    return active?.id ?? jobs[0]?.id ?? null
  }, [jobs])

  const highlightedJobQuery = useQuery({
    queryKey: ["system-job-detail", highlightedJobId],
    queryFn: async () => {
      if (!clients || !highlightedJobId) return null
      return getJob(clients, highlightedJobId)
    },
    enabled: Boolean(clients && highlightedJobId),
    refetchInterval: 10_000,
  })

  const highlightedJob =
    highlightedJobQuery.data ??
    (highlightedJobId ? (jobs.find((job) => job.id === highlightedJobId) ?? null) : null)

  const jobStatusLabel = (value: JobStatus) => {
    switch (value) {
      case JobStatus.JOB_STATUS_RUNNING:
        return t("jobRunning")
      case JobStatus.JOB_STATUS_PENDING:
        return t("jobPending")
      case JobStatus.JOB_STATUS_SUCCEEDED:
        return t("jobDone")
      case JobStatus.JOB_STATUS_FAILED:
        return t("jobFailed")
      default:
        return t("jobPending")
    }
  }

  const jobTypeLabel = (value: JobType) => {
    switch (value) {
      case JobType.JOB_TYPE_PARSE:
        return t("jobTypeParse")
      case JobType.JOB_TYPE_STORYBOARD_TEXT:
        return t("jobTypeStoryboardText")
      case JobType.JOB_TYPE_IMAGE_SKETCH:
        return t("jobTypeImageSketch")
      case JobType.JOB_TYPE_IMAGE_COLOR:
        return t("jobTypeImageColor")
      case JobType.JOB_TYPE_IMAGE_FINAL:
        return t("jobTypeImageFinal")
      case JobType.JOB_TYPE_EDIT_FRAME:
        return t("jobTypeEditFrame")
      case JobType.JOB_TYPE_ANIMATE_FRAME:
        return t("jobTypeAnimateFrame")
      case JobType.JOB_TYPE_EXPORT:
        return t("jobTypeExport")
      default:
        return t("jobTypeUnknown")
    }
  }

  const handleRefresh = () => {
    refresh()
    void jobsQuery.refetch()
    if (highlightedJobId) {
      void highlightedJobQuery.refetch()
    }
  }

  const toneClasses = {
    ok: "border-emerald-200 bg-emerald-50 text-emerald-900",
    warn: "border-amber-200 bg-amber-50 text-amber-900",
    error: "border-red-200 bg-red-50 text-red-900",
  }[severity]

  return (
    <div
      className={cn(
        "rounded-full border bg-white/90 px-3 py-1 text-xs text-slate-700 shadow-sm transition-all duration-200 hover:shadow",
        expanded && "rounded-2xl px-4 py-3",
        toneClasses,
        className,
      )}
    >
      <div className="flex items-center gap-2">
        <button
          type="button"
          className="inline-flex items-center gap-2 text-xs font-semibold"
          aria-expanded={expanded}
          onClick={() => setExpanded((prev) => !prev)}
        >
          <Server className="h-3.5 w-3.5" />
          <span>{status === "offline" ? t("systemStatusOffline") : t("systemStatusOnline")}</span>
          <ChevronDown
            className={cn("h-3 w-3 transition-transform", expanded && "rotate-180")}
            strokeWidth={2}
          />
        </button>
        <Button
          type="button"
          variant="ghost"
          size="sm"
          className="ml-auto h-7 rounded-full px-2 text-[0.7rem]"
          onClick={() => {
            setDismissedAlertIds([])
            handleRefresh()
          }}
        >
          <RefreshCw className={cn("h-3 w-3", jobsQuery.isFetching && "animate-spin")} />
        </Button>
      </div>
      {expanded && (
        <>
          <div className="mt-2 flex flex-wrap items-center gap-2 text-[0.7rem] uppercase tracking-[0.3em]">
            {metrics.map((metric) => (
              <span key={metric.label} className="flex items-center gap-1">
                <Zap className="h-3 w-3" />
                {metric.label}: {metric.value}
              </span>
            ))}
          </div>
          {status === "offline" && error?.message && (
            <p className="mt-1 text-[0.7rem] text-current/80">{error.message}</p>
          )}
          <div className="mt-3 rounded-2xl border border-current/30 bg-white/60 p-3">
            <div className="flex flex-wrap items-center gap-2 text-[0.7rem] font-semibold uppercase tracking-[0.3em] text-current/80">
              <span>{t("systemHighlightedJob")}</span>
              {jobsQuery.isFetching ? (
                <span className="text-[0.65rem] lowercase text-current/60">{t("loading")}</span>
              ) : null}
            </div>
            {jobsQuery.isError ? (
              <p className="mt-2 text-[0.7rem] text-red-600">
                {jobsQuery.error instanceof Error ? jobsQuery.error.message : t("systemJobsError")}
              </p>
            ) : null}
            {!jobsQuery.isError && jobs.length === 0 ? (
              <p className="mt-2 text-[0.7rem] text-muted-foreground">{t("systemJobsEmpty")}</p>
            ) : null}
            {highlightedJob ? (
              <div className="mt-3 space-y-2 text-[0.7rem] text-slate-800">
                <div className="flex flex-wrap items-center gap-3 text-[0.7rem] font-medium">
                  <span className="rounded-full bg-current/10 px-2 py-0.5 text-[0.65rem] uppercase tracking-widest text-current/70">
                    {jobTypeLabel(highlightedJob.jobType)}
                  </span>
                  <span>{jobStatusLabel(highlightedJob.status)}</span>
                </div>
                <div className="flex flex-wrap gap-3 text-[0.68rem] text-muted-foreground">
                  <span>
                    {t("systemJobId")}: {highlightedJob.id.slice(-8)}
                  </span>
                  <span>
                    {t("systemJobUpdated", {
                      time: highlightedJob.updatedAt
                        ? new Date(highlightedJob.updatedAt).toLocaleTimeString()
                        : "—",
                    })}
                  </span>
                </div>
                <div className="h-1.5 w-full overflow-hidden rounded-full bg-current/10">
                  <div
                    className="h-full rounded-full bg-current"
                    style={{ width: `${highlightedJob.progress ?? 0}%` }}
                  />
                </div>
              </div>
            ) : null}
          </div>
          {alerts.length > 0 && (
            <div className="mt-2 flex flex-wrap gap-2">
              {alerts.map((alert) => (
                <div
                  key={alert.id}
                  className="inline-flex items-center gap-2 rounded-full border border-current/30 px-3 py-1 text-[0.65rem]"
                >
                  <span>{alert.message}</span>
                  <button
                    type="button"
                    className="underline"
                    onClick={() => {
                      handleRefresh()
                      setDismissedAlertIds((prev) => [...prev, alert.id])
                    }}
                  >
                    {alert.actionLabel}
                  </button>
                </div>
              ))}
            </div>
          )}
        </>
      )}
    </div>
  )
}
