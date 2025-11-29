import { useCallback, useEffect, useMemo, useRef, useState } from "react"
import { motion } from "framer-motion"
import { useNavigate, useParams } from "react-router-dom"
import { Header } from "@/components/Header"
import { AlertTriangle, ArrowLeft, CheckCircle2, Loader2, Pencil, Sparkles } from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"
import { toast } from "sonner"
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query"
import {
  editFrame as editFrameRequest,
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

const Editor = () => {
  const { id } = useParams()
  const navigate = useNavigate()
  const { t } = useLanguage()
  const [prompt, setPrompt] = useState("")
  const [addObject, setAddObject] = useState(false)
  const [removeObject, setRemoveObject] = useState(false)
  const [editedImageUrl, setEditedImageUrl] = useState<string | null>(null)
  const [previewMode, setPreviewMode] = useState<"latest" | "original">("latest")
  const { clients } = useApi()
  const { notifyJobFailure } = useNotifications()
  const generationId = id ?? ""
  const queryClient = useQueryClient()
  const pendingJobIdRef = useRef<string | null>(null)
  const failedJobIdsRef = useRef(new Set<string>())
  const completedJobIdsRef = useRef(new Set<string>())

  const { data: generationResult } = useQuery({
    queryKey: ["editor", generationId],
    queryFn: async () => {
      if (!clients || !generationId) return null
      return findGenerationById(clients, generationId)
    },
    enabled: Boolean(clients && generationId),
  })

  const taskId = generationResult?.taskId ?? ""
  const generation = generationResult?.generation
  const sceneId = generation?.sceneId ?? ""
  const previewImage = generation ? toUiGeneration(generation).imageUrl : ""
  const previewImageRef = useRef(previewImage)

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
    queryKey: ["frameJobs", generationId, "edit"],
    queryFn: async () => {
      if (!clients || !generation || !taskId || !sceneId) return []
      return listFrameJobs(clients, {
        taskId,
        sceneId,
        generationId: generation.id,
        jobType: FrameJobType.EDIT,
        limit: 50,
      })
    },
    enabled: Boolean(clients && generation && taskId && sceneId),
    refetchInterval: (_data) => {
      const hasActive = (data ?? []).some(
        (job) => job.status === FrameJobStatus.PENDING || job.status === FrameJobStatus.RUNNING,
      )
      return hasActive ? 3_000 : false
    },
  })

  const frameJobs = useMemo<UiFrameJob[]>(
    () => (frameJobsQuery.data ?? []).map((job) => toUiFrameJob(job)),
    [frameJobsQuery.data],
  )

  const editJobs = useMemo<UiFrameJob[]>(() => {
    return frameJobs
      .filter((job) => job.type === "edit")
      .sort((a, b) => Date.parse(b.createdAt || "") - Date.parse(a.createdAt || ""))
  }, [frameJobs])

  const activeJob = useMemo(
    () => editJobs.find((job) => job.status === "pending" || job.status === "running") ?? null,
    [editJobs],
  )

  const latestSucceededJob = useMemo(
    () => editJobs.find((job) => job.status === "succeeded" && job.resultUrl) ?? null,
    [editJobs],
  )

  const currentJob = activeJob ?? editJobs[0] ?? null
  const hasPendingJobs = Boolean(activeJob) || Boolean(pendingJobIdRef.current)
  const jobProgress = activeJob?.progress ?? 0

  const jobEventsQuery = useQuery({
    queryKey: ["frameJobEvents", currentJob?.id],
    queryFn: async () => {
      if (!clients || !currentJob?.id) return []
      return listFrameJobEvents(clients, currentJob.id)
    },
    enabled: Boolean(clients && currentJob?.id),
    refetchInterval: (_data) => {
      if (!currentJob) return false
      const isActive = currentJob.status === "pending" || currentJob.status === "running"
      return isActive ? 2_000 : false
    },
  })

  const jobEvents = useMemo<UiFrameJobEvent[]>(
    () => (jobEventsQuery.data ?? []).map((event) => toUiFrameJobEvent(event)),
    [jobEventsQuery.data],
  )

  useEffect(() => {
    if (previewImageRef.current !== previewImage) {
      previewImageRef.current = previewImage
      setEditedImageUrl(null)
      setPreviewMode("latest")
    }
  }, [previewImage])

  useEffect(() => {
    if (!latestSucceededJob?.resultUrl) return
    if (editedImageUrl !== latestSucceededJob.resultUrl) {
      setEditedImageUrl(latestSucceededJob.resultUrl)
      setPreviewMode("latest")
    }
    if (!completedJobIdsRef.current.has(latestSucceededJob.id)) {
      completedJobIdsRef.current.add(latestSucceededJob.id)
      toast.success(t("changesSaved"))
    }
  }, [editedImageUrl, latestSucceededJob, t])

  useEffect(() => {
    if (!pendingJobIdRef.current) return
    const job = editJobs.find((item) => item.id === pendingJobIdRef.current)
    if (!job) return
    if (job.status === "succeeded" || job.status === "failed") {
      pendingJobIdRef.current = null
    }
  }, [editJobs])

  const displayedPreview =
    previewMode === "latest" && editedImageUrl ? editedImageUrl : previewImage

  const getPromptPreview = (job: UiFrameJob | null) => {
    if (!job) return ""
    const promptText = job.payload.prompt ?? ""
    if (!promptText) return t("editPrompt")
    return promptText.length > 96 ? `${promptText.slice(0, 96)}…` : promptText
  }

  const formatJobEventStatus = (status: UiFrameJobEvent["status"]) => {
    if (status === "succeeded") return t("jobDone")
    if (status === "failed") return t("jobFailed")
    if (status === "running") return t("jobRunning")
    return t("jobPending")
  }

  const { mutate: mutateEditFrame, isPending: isEditMutationPending } = useMutation({
    mutationFn: async ({
      promptText,
      addObjects,
      removeObjects,
    }: {
      promptText: string
      addObjects: string[]
      removeObjects: string[]
    }) => {
      if (!clients || !generation || !taskId || !sceneId || !targetFrame) {
        throw new Error("Missing prerequisites for edit job")
      }
      const job = await editFrameRequest(clients, {
        taskId,
        sceneId,
        frameId: targetFrame.id,
        generationId: generation.id,
        prompt: promptText,
        addObjects,
        removeObjects,
        negativePrompt: "",
        seed: 0,
        author: t("youLabel"),
      })
      return job
    },
    onSuccess: (job) => {
      pendingJobIdRef.current = job.id
      queryClient.setQueryData<FrameJob[] | undefined>(
        ["frameJobs", generationId, "edit"],
        (previous) => {
          const next = [job, ...(previous ?? [])]
          const deduplicated = new Map(next.map((item) => [item.id, item]))
          return Array.from(deduplicated.values())
        },
      )
      toast.success(t("editorJobQueued"))
      setPrompt("")
    },
    onError: (error) => {
      console.error(error)
      toast.error(t("editorRequestFailed"))
    },
  })

  const runEditJob = useCallback(
    ({
      prompt: promptText,
      addObjects,
      removeObjects,
    }: {
      prompt: string
      addObjects: string[]
      removeObjects: string[]
    }) => {
      if (!clients || !generation || !taskId || !sceneId || !targetFrame) {
        toast.error(t("editorFrameUnavailable"))
        return
      }

      mutateEditFrame({ promptText, addObjects, removeObjects })
    },
    [clients, generation, mutateEditFrame, sceneId, t, taskId, targetFrame],
  )

  useEffect(() => {
    editJobs.forEach((job) => {
      if (job.status !== "failed") return
      if (failedJobIdsRef.current.has(job.id)) return
      failedJobIdsRef.current.add(job.id)
      const promptPreview = job.payload.prompt ?? job.id
      notifyJobFailure({
        jobLabel: promptPreview,
        onRetry: job.payload.prompt
          ? () => {
              setPrompt(job.payload.prompt ?? "")
              setAddObject(Boolean(job.payload.addObjects?.length))
              setRemoveObject(Boolean(job.payload.removeObjects?.length))
              runEditJob({
                prompt: job.payload.prompt ?? "",
                addObjects: job.payload.addObjects ?? [],
                removeObjects: job.payload.removeObjects ?? [],
              })
            }
          : undefined,
        onDowngrade: undefined,
      })
    })
  }, [editJobs, notifyJobFailure, runEditJob])

  const isProcessing =
    isEditMutationPending ||
    hasPendingJobs ||
    editJobs.some((job) => job.status === "pending" || job.status === "running")

  const handleApplyChanges = () => {
    const normalizedPrompt = prompt.trim()
    if (!normalizedPrompt) {
      toast.error(t("editorPromptRequired"))
      return
    }
    const addObjects = addObject ? ["auto"] : []
    const removeObjects = removeObject ? ["auto"] : []
    runEditJob({ prompt: normalizedPrompt, addObjects, removeObjects })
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
            <h1 className="mb-2 text-3xl font-semibold tracking-tight">{t("editorTitle")}</h1>
            <p className="text-[15px] text-muted-foreground">{t("editorSubtitle")}</p>
          </div>

          <div className="grid gap-6 lg:grid-cols-2">
            {/* Image Preview */}
            <motion.div
              initial={{ opacity: 0, x: -20 }}
              animate={{ opacity: 1, x: 0 }}
              className="rounded-2xl border border-border/40 bg-white/50 p-6 backdrop-blur-xl"
            >
              <div className="mb-4 flex flex-wrap items-center justify-between gap-3">
                <div className="inline-flex rounded-full bg-white/70 p-1 text-xs font-semibold text-muted-foreground">
                  <button
                    type="button"
                    className={`rounded-full px-3 py-1 transition ${
                      previewMode === "latest" && editedImageUrl ? "bg-primary text-white" : ""
                    }`}
                    onClick={() => editedImageUrl && setPreviewMode("latest")}
                    disabled={!editedImageUrl}
                  >
                    {t("editorLatestFrame")}
                  </button>
                  <button
                    type="button"
                    className={`rounded-full px-3 py-1 transition ${
                      previewMode === "original" ? "bg-slate-900/5 text-foreground" : ""
                    }`}
                    onClick={() => setPreviewMode("original")}
                  >
                    {t("editorOriginalFrame")}
                  </button>
                </div>
                {editedImageUrl && previewMode === "latest" && (
                  <span className="inline-flex items-center gap-2 rounded-full bg-emerald-50 px-3 py-1 text-[11px] font-semibold text-emerald-700">
                    <Sparkles className="h-3.5 w-3.5" strokeWidth={2} />
                    {t("editorUpdatedBadge")}
                  </span>
                )}
              </div>
              <div className="aspect-video overflow-hidden rounded-xl bg-gray-50">
                <img
                  src={displayedPreview}
                  alt="Storyboard frame"
                  className="h-full w-full object-cover"
                />
              </div>
            </motion.div>

            {/* Editor Controls */}
            <motion.div
              initial={{ opacity: 0, x: 20 }}
              animate={{ opacity: 1, x: 0 }}
              className="space-y-4"
            >
              <div className="rounded-2xl border border-border/40 bg-white/50 p-6 backdrop-blur-xl">
                <label className="mb-3 block text-sm font-medium" htmlFor="editor-prompt">
                  {t("editPrompt")}
                </label>
                <textarea
                  id="editor-prompt"
                  value={prompt}
                  onChange={(e) => setPrompt(e.target.value)}
                  placeholder={t("editorPromptPlaceholder")}
                  className="min-h-[200px] w-full resize-none rounded-xl border border-border/40 bg-white/50 p-4 text-sm backdrop-blur-xl focus:border-primary focus:outline-none focus:ring-2 focus:ring-primary/20"
                />
                <div className="mt-4 grid gap-2 text-sm text-muted-foreground md:grid-cols-2">
                  <label className="inline-flex items-center gap-2 rounded-xl border border-border/60 bg-white px-3 py-2">
                    <input
                      type="checkbox"
                      checked={addObject}
                      onChange={(event) => setAddObject(event.target.checked)}
                    />
                    {t("editorAddObject")}
                  </label>
                  <label className="inline-flex items-center gap-2 rounded-xl border border-border/60 bg-white px-3 py-2">
                    <input
                      type="checkbox"
                      checked={removeObject}
                      onChange={(event) => setRemoveObject(event.target.checked)}
                    />
                    {t("editorRemoveObject")}
                  </label>
                </div>
              </div>

              <div className="flex gap-3">
                <motion.button
                  type="button"
                  whileHover={{ scale: 1.02 }}
                  whileTap={{ scale: 0.98 }}
                  onClick={handleApplyChanges}
                  disabled={isProcessing}
                  className="flex flex-1 items-center justify-center gap-2 rounded-xl bg-primary px-6 py-3 font-medium text-primary-foreground transition-all hover:bg-primary/90 disabled:opacity-50"
                >
                  <Pencil className="h-4 w-4" strokeWidth={2} />
                  {isProcessing ? t("processingInProgress") : t("applyChanges")}
                </motion.button>
                <motion.button
                  type="button"
                  whileHover={{ scale: 1.02 }}
                  whileTap={{ scale: 0.98 }}
                  onClick={() => navigate(-1)}
                  className="rounded-xl border border-border/40 bg-white/50 px-6 py-3 font-medium backdrop-blur-xl transition-all hover:bg-white"
                >
                  {t("cancel")}
                </motion.button>
              </div>

              {currentJob && (
                <div className="rounded-2xl border border-border/40 bg-white/50 p-6 backdrop-blur-xl">
                  <div className="flex items-center justify-between gap-3">
                    <div>
                      <p className="text-xs uppercase tracking-[0.3em] text-muted-foreground">
                        {t("jobStatus")}
                      </p>
                      <p className="text-sm font-semibold text-foreground">
                        {getPromptPreview(currentJob)}
                      </p>
                      <p
                        className={`text-xs ${
                          currentJob.status === "failed"
                            ? "text-red-600"
                            : currentJob.status === "succeeded"
                              ? "text-emerald-600"
                              : "text-muted-foreground"
                        }`}
                      >
                        {currentJob.status === "succeeded"
                          ? t("jobDone")
                          : currentJob.status === "failed"
                            ? t("jobFailed")
                            : t("jobPending")}
                        {currentJob.status === "failed" && currentJob.error
                          ? ` · ${currentJob.error}`
                          : ""}
                      </p>
                    </div>
                    {currentJob.status === "succeeded" ? (
                      <CheckCircle2 className="h-6 w-6 text-emerald-500" />
                    ) : currentJob.status === "failed" ? (
                      <AlertTriangle className="h-6 w-6 text-red-500" />
                    ) : (
                      <Loader2 className="h-6 w-6 animate-spin text-primary" />
                    )}
                  </div>
                  {(currentJob.status === "pending" || currentJob.status === "running") && (
                    <>
                      <div className="mt-4 h-2 rounded-full bg-border/40">
                        <div
                          className="h-full rounded-full bg-primary transition-all"
                          style={{ width: `${jobProgress}%` }}
                        />
                      </div>
                      <p className="mt-2 text-xs text-muted-foreground">
                        {t("jobProgressLabel")}: {jobProgress}%
                      </p>
                    </>
                  )}
                  {currentJob.status === "failed" && !currentJob.error && (
                    <p className="mt-4 text-xs text-muted-foreground">{t("editorRequestFailed")}</p>
                  )}
                  {currentJob && (
                    <div className="mt-4 space-y-2">
                      <h3 className="text-xs font-semibold uppercase tracking-[0.3em] text-muted-foreground">
                        {t("jobEventsTitle")}
                      </h3>
                      {jobEvents.length > 0 ? (
                        <ul className="space-y-1 text-xs text-muted-foreground">
                          {jobEvents.map((event) => (
                            <li
                              key={event.id}
                              className="rounded-xl border border-border/60 bg-white/70 px-3 py-2"
                            >
                              <div className="flex items-center justify-between text-[0.7rem] font-medium text-foreground">
                                <span>{formatJobEventStatus(event.status)}</span>
                                <span>{new Date(event.createdAt).toLocaleTimeString()}</span>
                              </div>
                              <div className="mt-1 flex flex-wrap items-center justify-between gap-2 text-[0.65rem] text-muted-foreground">
                                <span className="flex-1">
                                  {event.message || t("jobEventNoMessage")}
                                </span>
                                {event.progress > 0 ? (
                                  <span className="text-muted-foreground/80">
                                    {event.progress}%
                                  </span>
                                ) : null}
                              </div>
                            </li>
                          ))}
                        </ul>
                      ) : (
                        <p className="text-xs text-muted-foreground">
                          {jobEventsQuery.isLoading ? t("jobEventsLoading") : t("jobEventsEmpty")}
                        </p>
                      )}
                    </div>
                  )}
                </div>
              )}
            </motion.div>
          </div>

          {editJobs.length > 0 && (
            <section className="rounded-2xl border border-border/40 bg-white/80 p-6 shadow-sm backdrop-blur-xl">
              <h2 className="text-sm font-semibold uppercase tracking-[0.3em] text-muted-foreground">
                {t("jobHistoryTitle")}
              </h2>
              <ul className="mt-4 space-y-3 text-sm">
                {editJobs.map((job) => {
                  const statusIcon =
                    job.status === "succeeded" ? (
                      <CheckCircle2 className="h-4 w-4 text-emerald-500" />
                    ) : job.status === "failed" ? (
                      <AlertTriangle className="h-4 w-4 text-red-500" />
                    ) : (
                      <Loader2 className="h-4 w-4 animate-spin text-muted-foreground" />
                    )
                  return (
                    <li
                      key={job.id}
                      className="flex items-center justify-between rounded-xl border border-border/60 bg-white px-3 py-2"
                    >
                      <div>
                        <p className="font-medium text-foreground">{getPromptPreview(job)}</p>
                        <p
                          className={`text-xs ${
                            job.status === "failed"
                              ? "text-red-600"
                              : job.status === "succeeded"
                                ? "text-emerald-600"
                                : "text-muted-foreground"
                          }`}
                        >
                          {job.status === "succeeded"
                            ? t("jobDone")
                            : job.status === "failed"
                              ? t("jobFailed")
                              : t("jobPending")}
                          {job.status === "failed" && job.error ? ` · ${job.error}` : ""}
                        </p>
                      </div>
                      <div className="flex items-center gap-2">{statusIcon}</div>
                    </li>
                  )
                })}
              </ul>
            </section>
          )}
        </motion.div>
      </main>
    </div>
  )
}

export default Editor
