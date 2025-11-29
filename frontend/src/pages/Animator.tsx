import { useCallback, useEffect, useMemo, useRef, useState } from "react"
import { motion } from "framer-motion"
import { useNavigate, useParams } from "react-router-dom"
import { Header } from "@/components/Header"
import {
  AlertTriangle,
  ArrowLeft,
  Download,
  Loader2,
  Play,
  Share2,
  CheckCircle2,
} from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"
import { toast } from "sonner"
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query"
import {
  animateFrame as animateFrameRequest,
  findGenerationById,
  listFrameJobEvents,
  listFrameJobs,
  listFrames,
  toUiFrame,
  toUiFrameJob,
  toUiFrameJobEvent,
  toUiGeneration,
  type UiFrame,
  type UiFrameJob,
  type UiFrameJobEvent,
} from "@/api"
import { useApi } from "@/contexts/ApiProvider"
import { useNotifications } from "@/contexts/NotificationCenter"
import { FrameJobStatus, FrameJobType, type FrameJob } from "@/api/generated/proto/wink/v1/task_pb"

const Animator = () => {
  const { id } = useParams()
  const navigate = useNavigate()
  const { t } = useLanguage()
  const [duration, setDuration] = useState(5)
  const [movement, setMovement] = useState("none")
  const [shareUrl, setShareUrl] = useState<string | null>(null)
  const [videoUrl, setVideoUrl] = useState<string | null>(null)
  const [previewTab, setPreviewTab] = useState<"frame" | "video">("frame")
  const { clients } = useApi()
  const { notifyJobFailure } = useNotifications()
  const generationId = id ?? ""
  const queryClient = useQueryClient()
  const pendingJobIdRef = useRef<string | null>(null)
  const failedJobsRef = useRef(new Set<string>())
  const completedJobsRef = useRef(new Set<string>())

  const { data: generationResult } = useQuery({
    queryKey: ["generation", generationId],
    queryFn: async () => {
      if (!clients || !generationId) return null
      return findGenerationById(clients, generationId)
    },
    enabled: Boolean(clients && generationId),
    staleTime: 15_000,
  })

  const taskId = generationResult?.taskId ?? ""
  const generation = generationResult?.generation
  const sceneId = generation?.sceneId ?? ""

  const previewImage = generation ? toUiGeneration(generation).imageUrl : ""

  const framesQuery = useQuery({
    queryKey: ["frames", sceneId],
    queryFn: async () => {
      if (!clients || !sceneId) return []
      return listFrames(clients, sceneId)
    },
    enabled: Boolean(clients && sceneId),
  })

  const frames = useMemo<UiFrame[]>(
    () => (framesQuery.data ?? []).map((frame) => toUiFrame(frame)),
    [framesQuery.data],
  )

  const targetFrame = useMemo(() => {
    if (!generation) return null
    return frames.find((frame) => frame.generationId === generation.id) ?? null
  }, [frames, generation])

  const frameJobsQuery = useQuery({
    queryKey: ["frameJobs", generationId, "animate"],
    queryFn: async () => {
      if (!clients || !generation || !taskId || !sceneId) return []
      return listFrameJobs(clients, {
        taskId,
        sceneId,
        generationId: generation.id,
        jobType: FrameJobType.ANIMATE,
        limit: 50,
      })
    },
    enabled: Boolean(clients && generation && taskId && sceneId),
    refetchInterval: (data) => {
      const hasActive = (data ?? []).some(
        (job) => job.status === FrameJobStatus.PENDING || job.status === FrameJobStatus.RUNNING,
      )
      return hasActive ? 3_000 : false
    },
  })

  const animationJobs = useMemo<UiFrameJob[]>(
    () =>
      (frameJobsQuery.data ?? [])
        .map((job) => toUiFrameJob(job))
        .filter((job) => job.type === "animate")
        .sort((a, b) => Date.parse(b.createdAt || "") - Date.parse(a.createdAt || "")),
    [frameJobsQuery.data],
  )

  const movements = useMemo(
    () => [
      { id: "none", label: t("none") },
      { id: "panLeft", label: t("panLeft") },
      { id: "panRight", label: t("panRight") },
      { id: "zoomIn", label: t("zoomIn") },
      { id: "zoomOut", label: t("zoomOut") },
    ],
    [t],
  )

  const movementLabels = useMemo(() => {
    return movements.reduce<Record<string, string>>((acc, item) => {
      acc[item.id] = item.label
      return acc
    }, {})
  }, [movements])

  const resolveShareLink = useCallback((link?: string | null) => {
    if (!link) return null
    if (link.startsWith("http")) return link
    if (typeof window === "undefined") return link
    return new URL(link, window.location.origin).toString()
  }, [])

  const copyShareLink = useCallback(
    async (link?: string | null) => {
      const target = resolveShareLink(link)
      if (!target) return
      try {
        if (navigator?.clipboard?.writeText) {
          await navigator.clipboard.writeText(target)
        } else {
          const textarea = document.createElement("textarea")
          textarea.value = target
          textarea.style.position = "fixed"
          textarea.style.opacity = "0"
          document.body.appendChild(textarea)
          textarea.select()
          document.execCommand("copy")
          document.body.removeChild(textarea)
        }
        toast.success(t("copySuccess"))
      } catch (error) {
        console.error(error)
        toast.error(t("copyFailed"))
      }
    },
    [resolveShareLink, t],
  )

  const { mutate: mutateAnimateFrame, isPending: isAnimateMutationPending } = useMutation({
    mutationFn: async ({
      movementId,
      durationValue,
      format,
      prompt: animationPrompt,
    }: {
      movementId: string
      durationValue: number
      format: string
      prompt: string
    }) => {
      if (!clients || !generation || !taskId || !sceneId || !targetFrame) {
        throw new Error("Missing prerequisites for animation")
      }
      const job = await animateFrameRequest(clients, {
        taskId,
        sceneId,
        frameId: targetFrame.id,
        generationId: generation.id,
        prompt: animationPrompt,
        movement: movementId,
        duration: String(durationValue),
        format,
        author: t("youLabel"),
      })
      return job
    },
    onSuccess: (job) => {
      pendingJobIdRef.current = job.id
      queryClient.setQueryData<FrameJob[] | undefined>(
        ["frameJobs", generationId, "animate"],
        (previous) => {
          const next = [job, ...(previous ?? [])]
          const deduplicated = new Map(next.map((item) => [item.id, item]))
          return Array.from(deduplicated.values())
        },
      )
      toast.success(t("animatorJobQueued"))
      setVideoUrl(null)
      setPreviewTab("frame")
      setShareUrl(null)
    },
    onError: (error) => {
      console.error(error)
      toast.error(t("animatorRequestFailed"))
    },
  })

  const activeJob =
    animationJobs.find((job) => job.status === "pending" || job.status === "running") ?? null
  const latestCompletedJob =
    animationJobs.find((job) => job.status === "succeeded" && job.resultUrl) ?? null
  const hasPendingJobs = Boolean(activeJob) || Boolean(pendingJobIdRef.current)
  const jobProgress = activeJob?.progress ?? 0
  const currentJob = activeJob ?? animationJobs[0] ?? null

  const jobEventsQuery = useQuery({
    queryKey: ["frameJobEvents", currentJob?.id],
    queryFn: async () => {
      if (!clients || !currentJob?.id) return []
      return listFrameJobEvents(clients, currentJob.id)
    },
    enabled: Boolean(clients && currentJob?.id),
    refetchInterval: () => {
      if (!currentJob) return false
      const isActive = currentJob.status === "pending" || currentJob.status === "running"
      return isActive ? 2_000 : false
    },
  })

  const jobEvents = useMemo<UiFrameJobEvent[]>(
    () => (jobEventsQuery.data ?? []).map((event) => toUiFrameJobEvent(event)),
    [jobEventsQuery.data],
  )

  const runAnimation = useCallback(
    ({
      movement: movementId,
      duration: durationValue,
      format,
      prompt: animationPrompt,
    }: {
      movement: string
      duration: number
      format: string
      prompt?: string
    }) => {
      if (!clients || !generation || !taskId || !sceneId || !targetFrame) {
        toast.error(t("animatorFrameUnavailable"))
        return
      }
      mutateAnimateFrame({
        movementId,
        durationValue,
        format,
        prompt: animationPrompt ?? "",
      })
    },
    [clients, generation, mutateAnimateFrame, sceneId, t, taskId, targetFrame],
  )

  useEffect(() => {
    if (!latestCompletedJob?.resultUrl) return
    if (!completedJobsRef.current.has(latestCompletedJob.id)) {
      completedJobsRef.current.add(latestCompletedJob.id)
      toast.success(t("animationReady"))
    }
    setVideoUrl(latestCompletedJob.resultUrl)
    setPreviewTab("video")
    const resolved = resolveShareLink(latestCompletedJob.resultUrl)
    setShareUrl(resolved ?? latestCompletedJob.resultUrl)
  }, [latestCompletedJob, resolveShareLink, t])

  useEffect(() => {
    if (!pendingJobIdRef.current) return
    const job = animationJobs.find((item) => item.id === pendingJobIdRef.current)
    if (!job) return
    if (job.status === "succeeded" || job.status === "failed") {
      pendingJobIdRef.current = null
    }
  }, [animationJobs])

  useEffect(() => {
    animationJobs.forEach((job) => {
      if (job.status !== "failed") return
      if (failedJobsRef.current.has(job.id)) return
      failedJobsRef.current.add(job.id)
      const retryMovement = job.payload.movement ?? movement
      const retryDuration = Number(job.payload.duration ?? duration) || duration
      notifyJobFailure({
        jobLabel: job.payload.movement ?? job.id,
        onRetry: () =>
          runAnimation({
            movement: retryMovement,
            duration: retryDuration,
            format: String(job.payload.format ?? "mp4"),
            prompt: job.payload.prompt ?? "",
          }),
        onDowngrade: undefined,
      })
    })
  }, [animationJobs, duration, movement, notifyJobFailure, runAnimation])

  const downloadVideoFromLink = (link?: string | null) => {
    if (!link) return
    const anchor = document.createElement("a")
    anchor.href = resolveShareLink(link) ?? link
    anchor.download = "animator-preview.mp4"
    document.body.appendChild(anchor)
    anchor.click()
    document.body.removeChild(anchor)
  }

  const isProcessing =
    isAnimateMutationPending ||
    hasPendingJobs ||
    animationJobs.some((job) => job.status === "pending" || job.status === "running")

  const handleGenerate = () => {
    runAnimation({ movement, duration, format: "mp4" })
  }

  const animationHistory = animationJobs

  const renderStatusIcon = (job: UiFrameJob) => {
    if (job.status === "succeeded") return <CheckCircle2 className="h-4 w-4 text-emerald-500" />
    if (job.status === "failed") return <AlertTriangle className="h-4 w-4 text-red-500" />
    return <Loader2 className="h-4 w-4 animate-spin text-muted-foreground" />
  }

  const getJobLabel = (job: UiFrameJob) => {
    const movementId = job.payload.movement ?? movement
    const label = movementLabels[movementId] ?? movementId
    return `${t("cameraMovement")}: ${label}`
  }

  const formatJobEventStatus = (status: UiFrameJobEvent["status"]) => {
    if (status === "succeeded") return t("jobDone")
    if (status === "failed") return t("jobFailed")
    if (status === "running") return t("jobRunning")
    return t("jobPending")
  }

  if (!clients) {
    return (
      <div className="relative min-h-screen bg-background">
        <Header />
        <main className="flex min-h-[70vh] items-center justify-center px-6 text-sm text-muted-foreground">
          {t("apiConnecting")}
        </main>
      </div>
    )
  }

  return (
    <div className="relative min-h-screen bg-background">
      <div className="fixed inset-0 -z-10 overflow-hidden">
        <div className="absolute inset-0 bg-gradient-to-br from-white via-gray-50/50 to-white" />
      </div>

      <Header />

      <main className="container relative mx-auto px-6 pt-24 pb-16">
        <motion.div
          initial={{ opacity: 0, y: 20 }}
          animate={{ opacity: 1, y: 0 }}
          className="space-y-6"
        >
          <button
            type="button"
            onClick={() => navigate(-1)}
            className="flex items-center gap-2 text-sm text-muted-foreground transition-colors hover:text-foreground"
          >
            <ArrowLeft className="h-4 w-4" strokeWidth={2} />
            {t("backToStoryboards")}
          </button>

          <div>
            <h1 className="mb-2 text-3xl font-semibold tracking-tight">{t("animatorTitle")}</h1>
            <p className="text-[15px] text-muted-foreground">{t("animatorSubtitle")}</p>
          </div>

          <div className="grid gap-6 lg:grid-cols-2">
            {/* Image Preview */}
            <motion.div
              initial={{ opacity: 0, x: -20 }}
              animate={{ opacity: 1, x: 0 }}
              className="rounded-2xl border border-border/40 bg-white/50 p-6 backdrop-blur-xl"
            >
              <div className="mb-4 flex justify-center">
                <div className="inline-flex rounded-full bg-white/70 p-1 text-xs font-semibold text-muted-foreground">
                  <button
                    type="button"
                    className={`rounded-full px-3 py-1 transition ${
                      previewTab === "frame" ? "bg-primary text-white" : ""
                    }`}
                    onClick={() => setPreviewTab("frame")}
                  >
                    {t("animatorFrameTab")}
                  </button>
                  <button
                    type="button"
                    disabled={!videoUrl}
                    className={`rounded-full px-3 py-1 transition ${
                      previewTab === "video" ? "bg-indigo-50 text-indigo-600" : ""
                    } ${!videoUrl ? "opacity-50" : ""}`}
                    onClick={() => videoUrl && setPreviewTab("video")}
                  >
                    {t("animatorVideoTab")}
                  </button>
                </div>
              </div>
              {previewTab === "video" && videoUrl ? (
                <div className="aspect-video overflow-hidden rounded-xl border border-border/60 bg-black">
                  <video
                    key={videoUrl}
                    controls
                    loop
                    className="h-full w-full object-cover"
                    src={videoUrl}
                  >
                    <track
                      kind="captions"
                      src="/media/animator-preview.vtt"
                      label={t("animatorTitle")}
                      srcLang="en"
                      default
                    />
                  </video>
                </div>
              ) : (
                <div className="aspect-video overflow-hidden rounded-xl bg-gray-50">
                  <img
                    src={previewImage}
                    alt="Storyboard preview"
                    className="h-full w-full object-cover"
                  />
                </div>
              )}
              {videoUrl && (
                <div className="mt-3 flex flex-wrap gap-2 text-xs">
                  <button
                    type="button"
                    onClick={() => downloadVideoFromLink(videoUrl)}
                    className="inline-flex items-center gap-2 rounded-full border border-border/60 px-3 py-1 font-semibold text-muted-foreground transition hover:text-foreground"
                  >
                    <Download className="h-3.5 w-3.5" strokeWidth={2} />
                    {t("animatorDownload")}
                  </button>
                  <button
                    type="button"
                    onClick={() => copyShareLink(shareUrl ?? videoUrl)}
                    className="inline-flex items-center gap-2 rounded-full border border-border/60 px-3 py-1 font-semibold text-muted-foreground transition hover:text-foreground"
                  >
                    <Share2 className="h-3.5 w-3.5" strokeWidth={2} />
                    {t("copyShareLink")}
                  </button>
                </div>
              )}
              <div className="mt-4 rounded-xl border border-border/60 bg-white/90 p-4 text-sm text-muted-foreground">
                <div className="flex items-center justify-between text-xs uppercase tracking-[0.3em]">
                  <span>{t("jobStatus")}</span>
                  <span>
                    {jobProgress}% {t("completed")}
                  </span>
                </div>
                <div className="mt-3 h-2 rounded-full bg-border/50">
                  <div
                    className="h-full rounded-full bg-primary transition-all"
                    style={{ width: `${jobProgress}%` }}
                  />
                </div>
              </div>
              {currentJob && (
                <div className="mt-4 rounded-xl border border-border/60 bg-white/90 p-4 text-sm text-muted-foreground">
                  <div className="flex items-center justify-between text-xs uppercase tracking-[0.3em]">
                    <span>{t("jobEventsTitle")}</span>
                    {jobEventsQuery.isFetching ? (
                      <span className="text-[0.65rem] text-muted-foreground">{t("loading")}</span>
                    ) : null}
                  </div>
                  {jobEvents.length > 0 ? (
                    <ul className="mt-3 space-y-1 text-xs text-muted-foreground">
                      {jobEvents.map((event) => (
                        <li
                          key={event.id}
                          className="rounded-lg border border-border/60 bg-white/70 px-3 py-2"
                        >
                          <div className="flex items-center justify-between text-[0.7rem] font-medium text-foreground">
                            <span>{formatJobEventStatus(event.status)}</span>
                            <span>{new Date(event.createdAt).toLocaleTimeString()}</span>
                          </div>
                          <div className="mt-1 flex flex-wrap items-center justify-between gap-2 text-[0.65rem] text-muted-foreground">
                            <span className="flex-1">
                              {event.message || t("jobEventNoMessage")}
                            </span>
                            {event.progress > 0 ? <span>{event.progress}%</span> : null}
                          </div>
                        </li>
                      ))}
                    </ul>
                  ) : (
                    <p className="mt-3 text-xs text-muted-foreground">
                      {jobEventsQuery.isLoading ? t("jobEventsLoading") : t("jobEventsEmpty")}
                    </p>
                  )}
                </div>
              )}
            </motion.div>

            {/* Animation Controls */}
            <motion.div
              initial={{ opacity: 0, x: 20 }}
              animate={{ opacity: 1, x: 0 }}
              className="space-y-4"
            >
              <div className="rounded-2xl border border-border/40 bg-white/50 p-6 backdrop-blur-xl">
                <div className="mb-6">
                  <label className="mb-3 block text-sm font-medium" htmlFor="animation-duration">
                    {t("duration")}
                  </label>
                  <div className="flex items-center gap-4">
                    <input
                      id="animation-duration"
                      type="range"
                      min="3"
                      max="10"
                      value={duration}
                      onChange={(e) => setDuration(Number(e.target.value))}
                      className="flex-1"
                    />
                    <span className="min-w-[60px] text-sm font-medium">
                      {duration} {t("seconds")}
                    </span>
                  </div>
                </div>

                <fieldset className="border-0 p-0">
                  <legend className="mb-3 block text-sm font-medium">{t("cameraMovement")}</legend>
                  <div className="space-y-2">
                    {movements.map((mov) => (
                      <button
                        type="button"
                        key={mov.id}
                        onClick={() => setMovement(mov.id)}
                        className={`w-full rounded-xl border p-3 text-left text-sm font-medium transition-all ${
                          movement === mov.id
                            ? "border-primary bg-primary/5 text-primary"
                            : "border-border/40 bg-white/50 hover:bg-white"
                        }`}
                      >
                        {mov.label}
                      </button>
                    ))}
                  </div>
                </fieldset>
              </div>

              <motion.button
                type="button"
                whileHover={{ scale: 1.02 }}
                whileTap={{ scale: 0.98 }}
                onClick={handleGenerate}
                disabled={isProcessing}
                className="flex w-full items-center justify-center gap-2 rounded-xl bg-primary px-6 py-3 font-medium text-primary-foreground transition-all hover:bg-primary/90 disabled:opacity-50"
              >
                <Play className="h-4 w-4" strokeWidth={2} />
                {isProcessing ? t("creatingAnimationInProgress") : t("generateAnimation")}
              </motion.button>
            </motion.div>
          </div>

          {animationHistory.length > 0 && (
            <section className="rounded-2xl border border-border/40 bg-white/80 p-6 shadow-sm">
              <h2 className="text-sm font-semibold uppercase tracking-[0.3em] text-muted-foreground">
                {t("jobHistoryTitle")}
              </h2>
              <ul className="mt-4 space-y-3 text-sm">
                {animationHistory.map((item) => (
                  <li
                    key={item.id}
                    className="flex flex-wrap items-center justify-between gap-3 rounded-xl border border-border/60 bg-white px-3 py-2"
                  >
                    <div>
                      <p className="font-medium text-foreground">{getJobLabel(item)}</p>
                      <p className="text-xs text-muted-foreground">
                        {t("duration")}: {Number(item.payload.duration ?? duration)}s
                      </p>
                      <p
                        className={`text-xs ${
                          item.status === "failed"
                            ? "text-red-600"
                            : item.status === "succeeded"
                              ? "text-emerald-600"
                              : "text-muted-foreground"
                        }`}
                      >
                        {item.status === "succeeded"
                          ? t("jobDone")
                          : item.status === "failed"
                            ? t("jobFailed")
                            : t("jobPending")}
                      </p>
                    </div>
                    <div className="flex items-center gap-2">
                      {renderStatusIcon(item)}
                      {item.status === "succeeded" && item.resultUrl && (
                        <div className="flex items-center gap-1">
                          <button
                            type="button"
                            className="rounded-full border border-border/60 p-1 text-muted-foreground transition hover:text-foreground"
                            onClick={() => downloadVideoFromLink(item.resultUrl)}
                            aria-label={t("animatorDownload")}
                          >
                            <Download className="h-3.5 w-3.5" strokeWidth={2} />
                          </button>
                          <button
                            type="button"
                            className="rounded-full border border-border/60 p-1 text-muted-foreground transition hover:text-foreground"
                            onClick={() => copyShareLink(item.resultUrl)}
                            aria-label={t("copyShareLink")}
                          >
                            <Share2 className="h-3.5 w-3.5" strokeWidth={2} />
                          </button>
                        </div>
                      )}
                    </div>
                  </li>
                ))}
              </ul>
            </section>
          )}
        </motion.div>
      </main>
    </div>
  )
}

export default Animator
