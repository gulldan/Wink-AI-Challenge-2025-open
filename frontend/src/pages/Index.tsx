import { useCallback, useEffect, useMemo, useRef, useState } from "react"
import { useNavigate } from "react-router-dom"
import { Header } from "@/components/Header"
import { FileUpload } from "@/components/FileUpload"
import { ProjectCard } from "@/components/ProjectCard"
import { PrimaryActionCard } from "@/components/PrimaryActionCard"
import { toast } from "sonner"
import { useLanguage } from "@/contexts/LanguageContext"
import { AlertTriangle, CheckCircle2, FileText, Loader2, Search } from "lucide-react"
import { useMutation, useQueries, useQuery, useQueryClient } from "@tanstack/react-query"
import { listTasks, loadScenes, toUiTask, uploadAndParse } from "@/api"
import type { UploadPhaseUpdate } from "@/api"
import { useApi } from "@/contexts/ApiProvider"
import { Progress } from "@/components/ui/progress"
import { useNotifications } from "@/contexts/NotificationCenter"

const PAGE_SIZE = 24
const TASK_FETCH_LIMIT = 200
const SKELETON_KEYS = ["a", "b", "c", "d", "e"]
type GenerationsData = Awaited<ReturnType<typeof import("@/api").loadGenerations>>

type WizardStep = 1 | 2 | 3

type FileMetadata = {
  name: string
  sizeBytes: number
  readableSize: string
  type: string
  estimatedPages: number
  estimatedMinutes: number
}

type UploadJobPayload = {
  file: File
  signal: AbortSignal
  onProgress: (update: UploadPhaseUpdate) => void
}

const formatBytes = (bytes: number) => {
  if (!Number.isFinite(bytes) || bytes <= 0) return "0 B"
  const units = ["B", "KB", "MB", "GB"]
  const index = Math.min(units.length - 1, Math.floor(Math.log(bytes) / Math.log(1024)))
  const value = bytes / 1024 ** index
  return `${value.toFixed(value >= 100 || index === 0 ? 0 : 1)} ${units[index]}`
}

const estimatePages = (bytes: number) => Math.max(1, Math.round(bytes / 1800))
const estimateMinutes = (bytes: number) => Math.max(1, Math.min(6, Math.round(bytes / 1_500_000)))

const ProjectSkeleton = () => (
  <div className="flex h-full min-h-[220px] flex-col rounded-xl border border-border/40 bg-white p-6 shadow-sm">
    <div className="mb-6 flex items-center gap-3">
      <div className="h-9 w-9 rounded-full bg-muted animate-pulse" />
      <div className="h-4 w-24 rounded bg-muted animate-pulse" />
    </div>
    <div className="h-6 w-3/4 rounded bg-muted animate-pulse" />
    <div className="mt-auto grid grid-cols-2 gap-3">
      <div className="h-12 rounded-lg bg-muted animate-pulse" />
      <div className="h-12 rounded-lg bg-muted animate-pulse" />
    </div>
  </div>
)

const Index = () => {
  const { clients } = useApi()
  const { notifyUploadError, notifyLimit } = useNotifications()
  const queryClient = useQueryClient()
  const { t } = useLanguage()
  const navigate = useNavigate()

  const [isCreateMode, setIsCreateMode] = useState(false)
  const [search, setSearch] = useState("")
  const [visibleCount, setVisibleCount] = useState(PAGE_SIZE)
  const [wizardStep, setWizardStep] = useState<WizardStep>(1)
  const [selectedFile, setSelectedFile] = useState<File | null>(null)
  const [fileMetadata, setFileMetadata] = useState<FileMetadata | null>(null)
  const [uploadState, setUploadState] = useState<
    "idle" | "uploading" | "parsing" | "success" | "error" | "cancelled"
  >("idle")
  const [uploadController, setUploadController] = useState<AbortController | null>(null)
  const [uploadPercent, setUploadPercent] = useState(0)
  const [parsePhase, setParsePhase] = useState<"idle" | "running" | "completed">("idle")
  const [uploadError, setUploadError] = useState<string | null>(null)
  const [createdTaskId, setCreatedTaskId] = useState<string | null>(null)

  const prepareFileMetadata = (file: File): FileMetadata => ({
    name: file.name,
    sizeBytes: file.size,
    readableSize: formatBytes(file.size),
    type: file.type || t("unknownFormat"),
    estimatedPages: estimatePages(file.size),
    estimatedMinutes: estimateMinutes(file.size),
  })

  useEffect(() => {
    if (!isCreateMode) {
      if (uploadController && (uploadState === "uploading" || uploadState === "parsing")) {
        uploadController.abort()
      }
      setWizardStep(1)
      setSelectedFile(null)
      setFileMetadata(null)
      setUploadState("idle")
      setUploadPercent(0)
      setParsePhase("idle")
      setUploadError(null)
      setCreatedTaskId(null)
    }
  }, [isCreateMode, uploadController, uploadState])

  const [deletedTaskIds, setDeletedTaskIds] = useState<Set<string>>(new Set())

  const tasksQuery = useQuery({
    queryKey: ["tasks"],
    queryFn: () => {
      if (!clients) throw new Error("API client is not ready")
      return listTasks(clients, { limit: 200 })
    },
    enabled: Boolean(clients),
    staleTime: 60_000,
    gcTime: 5 * 60_000,
    refetchOnWindowFocus: false,
    refetchOnReconnect: true,
    keepPreviousData: true,
  })

  const allTasks = tasksQuery.data ?? []
  const tasks = useMemo(() => {
    if (!deletedTaskIds.size) return allTasks
    return allTasks.filter((task) => !deletedTaskIds.has(task.id))
  }, [allTasks, deletedTaskIds])

  useEffect(() => {
    if (!tasksQuery.data) return
    tasksQuery.data.forEach((task) => {
      queryClient.setQueryData(["task", task.id], task)
    })
  }, [tasksQuery.data, queryClient])

  const sceneQueries = useQueries({
    queries:
      clients && tasks.length > 0
        ? tasks.map((task) => ({
            queryKey: ["scenes", task.id],
            queryFn: () => loadScenes(clients, task.id),
            enabled: Boolean(clients),
            staleTime: 5 * 60_000,
          }))
        : [],
  })

  useEffect(() => {
    if (tasksQuery.status === "success" && tasks.length === 0) {
      setIsCreateMode(true)
    } else if (tasks.length > 0) {
      setIsCreateMode(false)
    }
  }, [tasksQuery.status, tasks.length])

  const limitNotifiedRef = useRef(false)
  useEffect(() => {
    if (tasks.length >= TASK_FETCH_LIMIT && !limitNotifiedRef.current) {
      notifyLimit({
        limitLabel: t("projectsLimitLabel"),
        suggestion: t("projectsLimitSuggestion"),
      })
      limitNotifiedRef.current = true
    }
  }, [notifyLimit, t, tasks.length])

  const uploadMutation = useMutation({
    mutationFn: ({ file, signal, onProgress }: UploadJobPayload) => {
      if (!clients) {
        throw new Error("API client is not ready")
      }
      return uploadAndParse(clients, file, {
        signal,
        onProgress,
      })
    },
    onSuccess: ({ upload, parse }) => {
      queryClient.setQueryData(["task", upload.id], parse.task)
      queryClient.setQueryData(["scenes", upload.id], parse.scenes)
      queryClient.invalidateQueries({ queryKey: ["generations", upload.id] })
      queryClient.invalidateQueries({ queryKey: ["tasks"] })
      setIsCreateMode(false)
      setUploadState("success")
      setParsePhase("completed")
      setCreatedTaskId(upload.id)
      toast.success(t("processingScreenplay"))
      const nextTaskId = upload.id
      setTimeout(() => {
        navigate(`/project/${nextTaskId}`)
      }, 1200)
    },
    onError: (mutationError: unknown) => {
      if (mutationError instanceof DOMException && mutationError.name === "AbortError") {
        setUploadState("cancelled")
        setUploadError(null)
        toast.info(t("uploadCancelled"))
        return
      }
      setUploadState("error")
      const fallbackMessage = t("uploadFailed")
      setUploadError(mutationError instanceof Error ? mutationError.message : fallbackMessage)
      notifyUploadError({
        filename: selectedFile?.name ?? t("untitled"),
        retry: () => {
          if (!selectedFile) return
          void handleStartParsing()
        },
      })
    },
    onSettled: () => {
      setUploadController(null)
    },
  })

  const handleFileUpload = async (file: File) => {
    setSelectedFile(file)
    setFileMetadata(prepareFileMetadata(file))
    setWizardStep(2)
    setUploadState("idle")
    setUploadPercent(0)
    setParsePhase("idle")
    setUploadError(null)
    setCreatedTaskId(null)
  }

  const handleProgressUpdate = (update: UploadPhaseUpdate) => {
    if (update.phase === "upload") {
      const percent =
        update.totalBytes > 0 ? Math.round((update.uploadedBytes / update.totalBytes) * 100) : 0
      setUploadPercent(percent)
      setUploadState("uploading")
    } else {
      setParsePhase(update.status)
      setUploadState(update.status === "completed" ? "success" : "parsing")
    }
  }

  const handleStartParsing = async () => {
    if (!selectedFile) return
    const controller = new AbortController()
    setUploadController(controller)
    setWizardStep(3)
    setUploadPercent(0)
    setUploadState("uploading")
    setUploadError(null)
    setParsePhase("idle")
    setCreatedTaskId(null)
    try {
      await uploadMutation.mutateAsync({
        file: selectedFile,
        signal: controller.signal,
        onProgress: handleProgressUpdate,
      })
    } catch {
      // errors handled in mutation callbacks
    }
  }

  const handleCancelUpload = () => {
    if (uploadController) {
      uploadController.abort()
      setWizardStep(2)
    }
  }

  const handleRetryUpload = () => {
    if (selectedFile) {
      setWizardStep(2)
      setUploadError(null)
      setUploadState("idle")
      setUploadPercent(0)
      setParsePhase("idle")
      return
    }
    setWizardStep(1)
  }

  const handleDeleteProject = useCallback(
    async (taskId: string) => {
      setDeletedTaskIds((prev) => {
        const next = new Set(prev)
        next.add(taskId)
        return next
      })
      queryClient.removeQueries({ queryKey: ["scenes", taskId] })
      queryClient.removeQueries({ queryKey: ["generations", taskId] })
      queryClient.removeQueries({ queryKey: ["task", taskId] })
    },
    [queryClient],
  )

  const handleSearchChange = (value: string) => {
    setSearch(value)
    setVisibleCount(PAGE_SIZE)
  }

  const wizardStepsConfig = useMemo(
    () => [
      { id: 1 as WizardStep, label: t("wizardStepSelect") },
      { id: 2 as WizardStep, label: t("wizardStepReview") },
      { id: 3 as WizardStep, label: t("wizardStepProcess") },
    ],
    [t],
  )

  const parseStatusText = useMemo(() => {
    if (parsePhase === "completed") {
      return t("parsingCompleted")
    }
    if (parsePhase === "running") {
      return t("parsingInProgress")
    }
    return t("parsingQueued")
  }, [parsePhase, t])

  const duplicateCounts = useMemo(() => {
    const counts: Record<string, number> = {}
    tasks.forEach((task) => {
      const key = (task.filename || "").trim().toLowerCase()
      if (!key) return
      counts[key] = (counts[key] ?? 0) + 1
    })
    return counts
  }, [tasks])

  const projects = useMemo(() => {
    return tasks.map((task, index) => {
      const normalized = toUiTask(task)
      const sceneCount = sceneQueries[index]?.data?.length ?? 0
      const generationCount =
        queryClient.getQueryData<GenerationsData>(["generations", task.id])?.length ?? 0
      const normalizedName = normalized.filename?.trim().toLowerCase()
      const duplicateWarning =
        normalizedName && duplicateCounts[normalizedName] > 1 ? t("duplicateFoundShort") : null
      return {
        id: normalized.id,
        filename: normalized.filename || t("untitled"),
        status: normalized.status,
        sceneCount,
        generationCount,
        duplicateWarning,
      }
    })
  }, [duplicateCounts, queryClient, sceneQueries, tasks, t])

  const filteredProjects = useMemo(() => {
    const normalizedSearch = search.trim().toLowerCase()
    if (!normalizedSearch) return projects
    return projects.filter((project) => project.filename.toLowerCase().includes(normalizedSearch))
  }, [projects, search])

  const visibleProjects = filteredProjects.slice(0, visibleCount)
  const hasMoreProjects = visibleCount < filteredProjects.length

  const showUploadView = isCreateMode
  const isLoadingInitial = tasksQuery.isLoading && !tasksQuery.data
  const progressValue = Math.min(100, Math.max(0, uploadState === "success" ? 100 : uploadPercent))
  const isProgressRunning = uploadState === "uploading" || uploadState === "parsing"
  const canStartParsing = Boolean(selectedFile && fileMetadata)
  const canCancelUpload = Boolean(uploadController && isProgressRunning)
  const canRetryUpload = uploadState === "error" || uploadState === "cancelled"

  if (!clients) {
    return (
      <div className="min-h-screen bg-slate-900/5">
        <Header />
        <main className="flex min-h-[70vh] items-center justify-center px-4 text-center text-sm text-muted-foreground">
          {t("apiConnecting")}
        </main>
      </div>
    )
  }

  return (
    <div className="min-h-screen bg-slate-900/5">
      <Header />

      <main className="relative mx-auto flex w-full max-w-6xl flex-col gap-10 px-4 pb-12 pt-28 lg:px-6 lg:pb-16 lg:pt-36">
        <div className="pointer-events-none absolute inset-x-0 top-0 -z-10 h-64 bg-gradient-to-b from-primary/10 via-transparent to-transparent" />
        {showUploadView ? (
          <section className="rounded-2xl border border-border/60 bg-white p-8 shadow-sm">
            <div className="space-y-6">
              <div className="space-y-4 text-center">
                <h1 className="whitespace-pre-line text-3xl font-semibold text-foreground md:text-4xl">
                  {t("uploadTitle")}
                </h1>
                <p className="mx-auto max-w-2xl text-base text-muted-foreground">
                  {t("uploadSubtitle")}
                </p>
              </div>

              {tasks.length > 0 && (
                <div className="flex justify-center">
                  <button
                    type="button"
                    onClick={() => setIsCreateMode(false)}
                    className="text-sm text-muted-foreground transition-colors hover:text-foreground"
                  >
                    {t("backToProjects")}
                  </button>
                </div>
              )}

              <div className="grid gap-3 text-sm sm:grid-cols-3">
                {wizardStepsConfig.map((step, index) => {
                  const isActive = wizardStep === step.id
                  const isCompleted = wizardStep > step.id
                  return (
                    <div
                      key={step.id}
                      className={`rounded-xl border px-4 py-3 text-left transition ${
                        isActive
                          ? "border-primary bg-primary/5"
                          : isCompleted
                            ? "border-emerald-200 bg-emerald-50"
                            : "border-border/60 bg-white"
                      }`}
                    >
                      <div className="flex items-center gap-3">
                        <span
                          className={`flex h-10 w-10 items-center justify-center rounded-full text-base font-semibold ${
                            isCompleted
                              ? "bg-emerald-500 text-white"
                              : isActive
                                ? "bg-primary text-primary-foreground"
                                : "bg-muted text-muted-foreground"
                          }`}
                        >
                          {isCompleted ? <CheckCircle2 className="h-5 w-5" /> : step.id}
                        </span>
                        <div>
                          <p className="text-[11px] font-semibold uppercase tracking-[0.35em] text-muted-foreground">
                            {t("wizardStepLabel")} {index + 1}
                          </p>
                          <p className="text-sm font-semibold text-foreground">{step.label}</p>
                        </div>
                      </div>
                    </div>
                  )
                })}
              </div>

              {wizardStep === 1 && (
                <div className="mt-6">
                  <FileUpload
                    onFileUpload={handleFileUpload}
                    isUploading={uploadMutation.isPending}
                    disableSuccessToast
                  />
                </div>
              )}

              {wizardStep === 2 && fileMetadata && (
                <div className="mt-6 grid gap-6 lg:grid-cols-[minmax(0,1fr),280px]">
                  <div className="rounded-xl border border-border/60 bg-white p-6">
                    <h2 className="text-xl font-semibold text-foreground">
                      {t("fileSummaryTitle")}
                    </h2>
                    <dl className="mt-5 grid gap-4 sm:grid-cols-2">
                      <div>
                        <dt className="text-xs uppercase tracking-[0.3em] text-muted-foreground">
                          {t("fileNameLabel")}
                        </dt>
                        <dd className="mt-1 break-words text-base font-medium text-foreground">
                          {fileMetadata.name}
                        </dd>
                      </div>
                      <div>
                        <dt className="text-xs uppercase tracking-[0.3em] text-muted-foreground">
                          {t("fileSizeLabel")}
                        </dt>
                        <dd className="mt-1 text-base font-medium">{fileMetadata.readableSize}</dd>
                      </div>
                      <div>
                        <dt className="text-xs uppercase tracking-[0.3em] text-muted-foreground">
                          {t("fileTypeLabel")}
                        </dt>
                        <dd className="mt-1 text-base font-medium">
                          {fileMetadata.type || t("unknownFormat")}
                        </dd>
                      </div>
                      <div>
                        <dt className="text-xs uppercase tracking-[0.3em] text-muted-foreground">
                          {t("estimatedPagesLabel")}
                        </dt>
                        <dd className="mt-1 text-base font-medium">
                          {fileMetadata.estimatedPages}
                        </dd>
                      </div>
                      <div>
                        <dt className="text-xs uppercase tracking-[0.3em] text-muted-foreground">
                          {t("estimatedTimeLabel")}
                        </dt>
                        <dd className="mt-1 text-base font-medium">
                          ≈ {fileMetadata.estimatedMinutes} {t("minutesShort")}
                        </dd>
                      </div>
                      <div>
                        <dt className="text-xs uppercase tracking-[0.3em] text-muted-foreground">
                          {t("encodingLabel")}
                        </dt>
                        <dd className="mt-1 text-base font-medium text-muted-foreground">
                          {t("encodingAuto")}
                        </dd>
                      </div>
                    </dl>
                  </div>
                  <div className="rounded-xl border border-border/60 bg-slate-50 p-5">
                    <p className="text-sm text-muted-foreground">{t("readyToParseHint")}</p>
                    <div className="mt-5 space-y-3">
                      <button
                        type="button"
                        onClick={handleStartParsing}
                        disabled={!canStartParsing || uploadMutation.isPending}
                        className="inline-flex w-full items-center justify-center gap-2 rounded-xl bg-foreground px-5 py-3 text-sm font-medium text-background transition hover:bg-foreground/90 disabled:cursor-not-allowed disabled:opacity-60"
                      >
                        {uploadMutation.isPending ? (
                          <Loader2 className="h-4 w-4 animate-spin" />
                        ) : null}
                        {t("startParsing")}
                      </button>
                      <button
                        type="button"
                        onClick={() => {
                          setWizardStep(1)
                          setSelectedFile(null)
                          setFileMetadata(null)
                        }}
                        className="inline-flex w-full items-center justify-center rounded-xl border border-border/60 bg-white px-5 py-3 text-sm font-medium text-foreground transition hover:border-foreground/60"
                      >
                        {t("changeFile")}
                      </button>
                    </div>
                  </div>
                </div>
              )}

              {wizardStep === 3 && (
                <div className="mt-6 grid gap-6 lg:grid-cols-[minmax(0,1fr),320px]">
                  <div className="rounded-2xl border border-border/60 bg-white/95 p-6 shadow-inner">
                    <div className="flex items-center justify-between gap-4">
                      <div>
                        <p className="text-xs font-semibold uppercase tracking-[0.3em] text-muted-foreground">
                          {t("uploadProgressTitle")}
                        </p>
                        <p className="mt-1 text-3xl font-semibold text-foreground">
                          {uploadState === "success" ? t("uploadStepReady") : `${progressValue}%`}
                        </p>
                      </div>
                      {uploadState === "success" ? (
                        <CheckCircle2 className="h-10 w-10 text-emerald-500" />
                      ) : uploadState === "error" ? (
                        <AlertTriangle className="h-10 w-10 text-amber-500" />
                      ) : (
                        <Loader2 className="h-10 w-10 animate-spin text-muted-foreground" />
                      )}
                    </div>
                    <Progress value={progressValue} className="mt-5" />
                    <dl className="mt-6 grid gap-4 sm:grid-cols-2">
                      <div>
                        <dt className="text-xs uppercase tracking-[0.3em] text-muted-foreground">
                          {t("progressUploading")}
                        </dt>
                        <dd className="mt-1 text-base font-semibold text-foreground">
                          {progressValue}%
                        </dd>
                      </div>
                      <div>
                        <dt className="text-xs uppercase tracking-[0.3em] text-muted-foreground">
                          {t("progressParsing")}
                        </dt>
                        <dd className="mt-1 text-base font-semibold text-foreground">
                          {parseStatusText}
                        </dd>
                      </div>
                    </dl>
                    {uploadError && (
                      <div className="mt-6 rounded-2xl border border-amber-200 bg-amber-50 px-4 py-3 text-sm text-amber-900">
                        {uploadError}
                      </div>
                    )}
                  </div>
                  <div className="flex flex-col gap-4 rounded-2xl border border-border/60 bg-white/90 p-5 shadow-inner">
                    <div>
                      <h3 className="text-sm font-semibold text-foreground">
                        {t("parsingStatusTitle")}
                      </h3>
                      <p className="text-xs text-muted-foreground">{t("parsingStatusHint")}</p>
                    </div>
                    <ul className="space-y-3 text-sm text-muted-foreground">
                      <li className="flex items-center gap-2">
                        <span
                          className={`h-2.5 w-2.5 rounded-full ${
                            uploadState === "uploading" ? "bg-primary" : "bg-muted"
                          }`}
                        />
                        {t("progressUploading")}
                      </li>
                      <li className="flex items-center gap-2">
                        <span
                          className={`h-2.5 w-2.5 rounded-full ${
                            uploadState === "parsing" || uploadState === "success"
                              ? "bg-primary"
                              : "bg-muted"
                          }`}
                        />
                        {t("progressParsing")} — {parseStatusText}
                      </li>
                    </ul>
                    {uploadState === "success" ? (
                      <p className="text-xs text-emerald-700">{t("autoRedirectNotice")}</p>
                    ) : (
                      <p className="text-xs text-muted-foreground">{t("progressHint")}</p>
                    )}
                    <div className="flex flex-col gap-2">
                      <button
                        type="button"
                        onClick={handleCancelUpload}
                        disabled={!canCancelUpload || uploadState === "success"}
                        className="rounded-xl border border-border/60 bg-white px-4 py-2 text-sm font-medium text-foreground transition hover:border-foreground/60 disabled:cursor-not-allowed disabled:opacity-50"
                      >
                        {t("cancelUpload")}
                      </button>
                      <button
                        type="button"
                        onClick={handleRetryUpload}
                        disabled={!canRetryUpload}
                        className="rounded-xl border border-dashed border-border/60 bg-white px-4 py-2 text-sm font-medium text-muted-foreground transition hover:border-foreground/60 hover:text-foreground disabled:cursor-not-allowed disabled:opacity-40"
                      >
                        {t("retryUpload")}
                      </button>
                      {uploadState === "success" && createdTaskId && (
                        <button
                          type="button"
                          onClick={() => navigate(`/project/${createdTaskId}`)}
                          className="rounded-2xl bg-primary px-4 py-2 text-sm font-semibold text-primary-foreground transition hover:bg-primary/90"
                        >
                          {t("openScenesButton")}
                        </button>
                      )}
                    </div>
                  </div>
                </div>
              )}
            </div>
          </section>
        ) : (
          <>
            <div className="space-y-3">
              <h1 className="text-3xl font-semibold text-foreground md:text-4xl">
                {t("myProjects")}
              </h1>
              {projects.length > 0 && (
                <div className="flex flex-col gap-2 sm:flex-row sm:items-center sm:justify-between">
                  <label className="flex w-full max-w-md items-center gap-2 rounded-xl border border-border/60 bg-white px-3 py-2 text-sm text-muted-foreground shadow-sm focus-within:border-primary focus-within:text-foreground focus-within:ring-2 focus-within:ring-primary/20">
                    <Search className="h-4 w-4" strokeWidth={2} />
                    <input
                      value={search}
                      onChange={(event) => handleSearchChange(event.target.value)}
                      placeholder={t("searchProjects") ?? ""}
                      className="w-full bg-transparent text-sm text-foreground outline-none"
                      type="search"
                    />
                  </label>
                  <span className="text-xs text-muted-foreground">
                    {filteredProjects.length} / {projects.length}
                  </span>
                </div>
              )}
            </div>

            <div className="grid grid-cols-1 gap-5 md:grid-cols-2 xl:grid-cols-3">
              <PrimaryActionCard title={t("newProject")} onClick={() => setIsCreateMode(true)} />

              {isLoadingInitial ? (
                SKELETON_KEYS.map((key) => <ProjectSkeleton key={`skeleton-${key}`} />)
              ) : visibleProjects.length > 0 ? (
                visibleProjects.map((project) => (
                  <ProjectCard
                    key={project.id}
                    project={project}
                    onDelete={() => handleDeleteProject(project.id)}
                  />
                ))
              ) : (
                <div className="col-span-full flex min-h-[220px] flex-col items-center justify-center rounded-2xl border border-dashed border-border/70 bg-white/70 p-10 text-center shadow-inner">
                  <div className="mb-4 flex h-14 w-14 items-center justify-center rounded-full bg-gradient-to-br from-primary/15 to-primary/30">
                    <FileText className="h-7 w-7 text-primary" strokeWidth={1.5} />
                  </div>
                  <h2 className="text-base font-semibold text-foreground">{t("noProjects")}</h2>
                  <p className="mt-2 max-w-sm text-sm text-muted-foreground">
                    {search
                      ? (t("searchNoResults") ?? t("uploadFirstScript"))
                      : t("uploadFirstScript")}
                  </p>
                </div>
              )}
            </div>

            {hasMoreProjects && (
              <div className="flex justify-center">
                <button
                  type="button"
                  onClick={() => setVisibleCount((count) => count + PAGE_SIZE)}
                  className="rounded-full border border-border/60 bg-white px-5 py-2 text-sm font-medium text-foreground shadow-sm transition hover:border-primary/50 hover:text-primary"
                >
                  {t("loadMoreProjects") ?? "Показать ещё"}
                </button>
              </div>
            )}
          </>
        )}
      </main>
    </div>
  )
}

export default Index
