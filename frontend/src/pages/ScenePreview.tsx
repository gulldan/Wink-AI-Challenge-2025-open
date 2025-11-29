import { useCallback, useEffect, useMemo, useState } from "react"
import { useNavigate, useParams, useSearchParams } from "react-router-dom"
import { Header } from "@/components/Header"
import { ArrowLeft, X } from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query"
import {
  createExportJob as createExportJobRequest,
  createFrameComment,
  createShot as createShotRequest,
  deleteFrameComment,
  deleteShot as deleteShotRequest,
  downloadExport,
  generateStoryboard,
  listFrameComments,
  listFrames,
  listJobs,
  selectScene,
  toUiFrame,
  updateShotScript as updateShotScriptRequest,
} from "@/api"
import {
  type ImageStyle,
  type QualityProfile,
  JobStatus,
  JobType,
} from "@/api/generated/proto/wink/v1/task_pb"
import type {
  UiExportFormat,
  UiExportJob,
  UiExportScope,
  UiQuality,
  UiShot,
} from "@/api/transformers"
import { ShotEditorDialog, type ShotEditorForm } from "@/components/ShotEditorDialog"
import { useApi } from "@/contexts/ApiProvider"
import { useNotifications } from "@/contexts/NotificationCenter"
import { isGatewayTimeoutError } from "@/utils/errorUtils"
import {
  Dialog,
  DialogContent,
  DialogFooter,
  DialogHeader,
  DialogTitle,
} from "@/components/ui/dialog"
import { Button } from "@/components/ui/button"
import { Input } from "@/components/ui/input"
import { Label } from "@/components/ui/label"
import { Textarea } from "@/components/ui/textarea"
import { Switch } from "@/components/ui/switch"
import { Slider } from "@/components/ui/slider"
import { ExportDialog } from "@/components/ExportDialog"
import {
  useSceneData,
  useGenerations,
  useAuditHistory,
  useStyleOptions,
  useExportJobs,
  SceneHeader,
  ActionsBar,
  GenerationGallery,
  GenerationHistory,
  ShotTimeline,
  ShotPreview,
  AuditHistory,
  QualitySelector,
  FIDELITY_TO_UI_QUALITY,
  UI_QUALITY_TO_PROTO,
  QUALITY_LABEL_KEYS,
  EXPORT_FORMAT_TO_ENUM,
  EXPORT_SCOPE_TO_ENUM,
  qualityPercentToLevel,
  type HistoryEntry,
} from "@/features/scene-preview"

const UI_QUALITY_TO_PROFILE_ID: Record<UiQuality, string> = {
  bad: "sketch",
  ok: "color",
  great: "final",
  unset: "color",
}

const METADATA_FIDELITY_TO_UI_QUALITY: Record<string, UiQuality> = {
  professional: "great",
  color: "ok",
  sketch: "bad",
}

type GenerationJobMetadata = {
  sceneId?: string
  quality?: UiQuality
  shotIds: string[]
  totalShots: number
  seed?: number
  guidance?: number
  negativePrompt?: string
  regenerateExisting?: boolean
}

const parseGenerationJobMetadata = (metadata: string | undefined): GenerationJobMetadata | null => {
  if (!metadata) return null
  try {
    const raw = JSON.parse(metadata) as Record<string, unknown>
    const shotIds = Array.isArray(raw.shot_ids)
      ? raw.shot_ids.filter((item): item is string => typeof item === "string")
      : []
    const selectedShots = typeof raw.selected_shots === "number" ? raw.selected_shots : undefined
    const totalShots = selectedShots && selectedShots > 0 ? selectedShots : shotIds.length
    const qualityString = typeof raw.quality === "string" ? raw.quality : undefined
    const quality = qualityString ? METADATA_FIDELITY_TO_UI_QUALITY[qualityString] : undefined
    const seed = typeof raw.seed === "number" ? raw.seed : undefined
    const guidance = typeof raw.guidance === "number" ? raw.guidance : undefined
    const negativePrompt = typeof raw.negative_prompt === "string" ? raw.negative_prompt : undefined
    const sceneId = typeof raw.scene_id === "string" ? raw.scene_id : undefined
    const regenerateExisting =
      typeof raw.regenerate_existing === "boolean" ? raw.regenerate_existing : undefined
    return {
      sceneId,
      quality,
      shotIds,
      totalShots,
      seed,
      guidance,
      negativePrompt,
      regenerateExisting,
    }
  } catch (error) {
    console.warn("Failed to parse generation job metadata", error)
    return null
  }
}

const resolveShotOrder = (requestedIds: string[], orderedIds: string[], totalShots: number) => {
  if (requestedIds.length > 0) {
    const allowed = new Set(orderedIds)
    const filtered = requestedIds.filter((id) => allowed.has(id))
    if (filtered.length > 0) {
      return filtered
    }
  }
  if (totalShots > 0) {
    return orderedIds.slice(0, totalShots)
  }
  return orderedIds
}

const buildShotProgressMap = (shotIds: string[], progress: number) => {
  if (shotIds.length === 0) return {}
  const map: Record<string, number> = {}
  if (progress >= 100) {
    shotIds.forEach((id) => {
      map[id] = 100
    })
    return map
  }
  const totalShots = shotIds.length
  const normalized = Math.max(0, Math.min(80, progress - 10))
  const perShotWindow = totalShots > 0 ? 80 / totalShots : 0
  const completedShots =
    perShotWindow > 0 ? Math.min(totalShots, Math.floor(normalized / perShotWindow)) : 0
  const remainder = perShotWindow > 0 ? Math.max(0, normalized - completedShots * perShotWindow) : 0
  shotIds.forEach((id, index) => {
    if (index < completedShots) {
      map[id] = 100
      return
    }
    if (index === completedShots && perShotWindow > 0) {
      map[id] = Math.min(100, (remainder / perShotWindow) * 100)
      return
    }
    map[id] = 0
  })
  return map
}

const summarizeShotProgress = (totalShots: number, progress: number) => {
  if (totalShots <= 0) {
    return {
      completedShots: 0,
      percentage: Math.min(100, Math.max(0, progress)),
    }
  }
  if (progress >= 100) {
    return {
      completedShots: totalShots,
      percentage: 100,
    }
  }
  const normalized = Math.max(0, Math.min(80, progress - 10))
  const perShotWindow = totalShots > 0 ? 80 / totalShots : 0
  const completed =
    perShotWindow > 0 ? Math.min(totalShots, Math.floor(normalized / perShotWindow)) : 0
  return {
    completedShots: completed,
    percentage: Math.min(100, Math.max(0, progress)),
  }
}

const parseSeedFromString = (value: string) => {
  const parsed = Number.parseInt(value, 10)
  return Number.isFinite(parsed) && parsed > 0 ? parsed : undefined
}

const buildHistoryParams = (
  metadata?: GenerationJobMetadata | null,
  fallback?: { seed?: number; guidance?: number; negativePrompt?: string },
) => {
  const seed = metadata?.seed ?? fallback?.seed
  const guidance = metadata?.guidance ?? fallback?.guidance
  const negativePrompt = metadata?.negativePrompt ?? fallback?.negativePrompt
  if (seed === undefined && guidance === undefined && !negativePrompt) {
    return undefined
  }
  return { seed, guidance, negativePrompt }
}

const ScenePreview = () => {
  const { id } = useParams()
  const [searchParams] = useSearchParams()
  const navigate = useNavigate()
  const { t } = useLanguage()
  const { pushNotification } = useNotifications()
  const initialQuality = searchParams.get("quality") || "standard"
  const [selectedStyle, setSelectedStyle] = useState(initialQuality)
  const [isRequesting, setIsRequesting] = useState(false)
  const [isGenerationDialogOpen, setIsGenerationDialogOpen] = useState(false)
  const [generationScope, setGenerationScope] = useState<"selected" | "all">("selected")
  const [generationQuality, setGenerationQuality] = useState<UiQuality>("ok")
  const [generationStyleId, setGenerationStyleId] = useState("")
  const [regenerateExisting, setRegenerateExisting] = useState(false)
  const [generationSeed, setGenerationSeed] = useState("")
  const [generationNegativePrompt, setGenerationNegativePrompt] = useState("")
  const [generationGuidance, setGenerationGuidance] = useState<number | null>(null)
  const [selectedGenerationId, setSelectedGenerationId] = useState<string | null>(null)
  const [commentGenerationId, setCommentGenerationId] = useState<string | null>(null)
  const [commentFrameId, setCommentFrameId] = useState<string | null>(null)
  const [commentDraft, setCommentDraft] = useState("")
  const [commentCounts, setCommentCounts] = useState<Record<string, number>>({})
  const { clients } = useApi()
  const queryClient = useQueryClient()
  const sceneId = id ?? ""

  // Use feature hooks for data fetching
  const {
    taskId,
    scene: normalizedScene,
    shots: orderedShots,
  } = useSceneData({
    clients,
    sceneId,
  })

  const { generationsQuery, generations: sceneGenerations } = useGenerations({
    clients,
    taskId,
    sceneId,
  })

  const { exportJobs } = useExportJobs({
    clients,
    taskId,
    sceneId,
  })

  const imageStylesQuery = useQuery<{ styles: ImageStyle[]; qualityProfiles: QualityProfile[] }>({
    queryKey: ["imageStyles"],
    queryFn: async () => {
      if (!clients) return { styles: [], qualityProfiles: [] }
      const response = await clients.task.listImageStyles({})
      return {
        styles: response.styles ?? [],
        qualityProfiles: response.qualityProfiles ?? [],
      }
    },
    enabled: Boolean(clients),
    staleTime: 10 * 60 * 1000,
  })

  const [selectedShotId, setSelectedShotId] = useState("")
  const [selectedShotIds, setSelectedShotIds] = useState<string[]>([])

  const { sceneAuditQuery, shotAuditQuery, sceneAuditEvents, shotAuditEvents } = useAuditHistory({
    clients,
    sceneId,
    shotId: selectedShotId,
    t,
  })

  const [isExportDialogOpen, setIsExportDialogOpen] = useState(false)
  const [isGenerationHistoryOpen, setIsGenerationHistoryOpen] = useState(false)
  const [isShotEditorOpen, setIsShotEditorOpen] = useState(false)
  const [shotEditorMode, setShotEditorMode] = useState<"create" | "edit">("create")
  const [shotEditorShotId, setShotEditorShotId] = useState<string | null>(null)
  const [shotEditorInsertAfter, setShotEditorInsertAfter] = useState<string | null>(null)
  const [localCustomShots, setLocalCustomShots] = useState<Set<string>>(new Set())
  const [pendingRegenerationId, setPendingRegenerationId] = useState<string | null>(null)
  const [pendingDeleteId, setPendingDeleteId] = useState<string | null>(null)
  const [preferredExportFormat, setPreferredExportFormat] = useState<UiExportFormat>("pdf")
  const [downloadingExportId, setDownloadingExportId] = useState<string | null>(null)

  useEffect(() => {
    setSelectedShotId((previous) => {
      if (previous && orderedShots.some((shot) => shot.id === previous)) {
        return previous
      }
      return orderedShots[0]?.id ?? ""
    })
  }, [orderedShots])

  useEffect(() => {
    setSelectedShotIds((previous) =>
      previous.filter((shotId) => orderedShots.some((shot) => shot.id === shotId)),
    )
  }, [orderedShots])

  useEffect(() => {
    if (generationScope === "selected" && selectedShotIds.length === 0) {
      setGenerationScope("all")
    }
  }, [generationScope, selectedShotIds.length])

  const invalidateShotQueries = useCallback(() => {
    if (sceneId) {
      queryClient.invalidateQueries({ queryKey: ["scene", sceneId] })
      queryClient.invalidateQueries({ queryKey: ["sceneAudit", sceneId] })
      queryClient.invalidateQueries({ queryKey: ["storyboard-scene", sceneId] })
      queryClient.invalidateQueries({ queryKey: ["sceneProcessingStatus", sceneId] })
    }
    if (taskId) {
      queryClient.invalidateQueries({ queryKey: ["scenes", taskId] })
    }
  }, [queryClient, sceneId, taskId])

  const framesQuery = useQuery({
    queryKey: ["frames", sceneId],
    queryFn: async () => {
      if (!clients || !sceneId) return []
      return listFrames(clients, sceneId)
    },
    enabled: Boolean(clients && sceneId),
  })

  const generationJobsQuery = useQuery({
    queryKey: ["generation-jobs", taskId],
    queryFn: async () => {
      if (!clients || !taskId) return []
      return listJobs(clients, { taskId, limit: 50 })
    },
    enabled: Boolean(clients && taskId),
    refetchInterval: 10_000,
  })

  const toShotScriptInput = useCallback((form: ShotEditorForm) => {
    const sanitizeList = (list: string[]) =>
      list
        .map((value) => value.trim())
        .filter((value, index, array) => value && array.indexOf(value) === index)
    return {
      description: form.description?.trim() ?? "",
      camera: form.camera?.trim() ?? "",
      action: form.action?.trim() ?? "",
      notes: form.notes?.trim() ?? "",
      characters: sanitizeList(form.characters),
      locations: sanitizeList(form.locations),
      props: sanitizeList(form.props),
      tone: form.tone?.trim() ?? "",
      visualStyle: form.visualStyle?.trim() ?? "",
      timeOfDay: form.timeOfDay?.trim() ?? "",
      shotDuration: Number.isFinite(form.shotDuration) ? form.shotDuration : 0,
    }
  }, [])

  const resetShotEditorState = () => {
    setIsShotEditorOpen(false)
    setShotEditorShotId(null)
    setShotEditorInsertAfter(null)
  }

  const createShotMutation = useMutation({
    mutationFn: async (form: ShotEditorForm) => {
      if (!clients || !sceneId) {
        throw new Error("API client is not ready")
      }
      const actor = t("youLabel") ?? ""
      return createShotRequest(clients, {
        sceneId,
        afterShotId: form.insertAfterId,
        persistEntities: form.persistEntities,
        author: actor,
        script: toShotScriptInput(form),
      })
    },
    onSuccess: (shot) => {
      setSelectedShotId(shot.id)
      setLocalCustomShots((previous) => {
        const next = new Set(previous)
        next.add(shot.id)
        return next
      })
      invalidateShotQueries()
      pushNotification({
        kind: "success",
        title: t("notifyShotCreatedTitle"),
        description: t("notifyShotCreatedDescription"),
      })
      resetShotEditorState()
    },
    onError: (error) => {
      console.error(error)
      pushNotification({
        kind: "error",
        title: t("notifyShotCreateFailedTitle"),
        description: t("notifyShotCreateFailedDescription"),
      })
    },
  })

  const updateShotMutation = useMutation({
    mutationFn: async (form: ShotEditorForm) => {
      if (!clients || !shotEditorShotId) {
        throw new Error("Shot ID is not selected")
      }
      const actor = t("youLabel") ?? ""
      return updateShotScriptRequest(clients, {
        shotId: shotEditorShotId,
        author: actor,
        script: toShotScriptInput(form),
      })
    },
    onSuccess: (shot) => {
      setSelectedShotId(shot.id)
      invalidateShotQueries()
      if (shotEditorShotId) {
        queryClient.invalidateQueries({ queryKey: ["shotAudit", shotEditorShotId] })
      }
      pushNotification({
        kind: "success",
        title: t("notifyShotUpdatedTitle"),
        description: t("notifyShotUpdatedDescription"),
      })
      resetShotEditorState()
    },
    onError: (error) => {
      console.error(error)
      pushNotification({
        kind: "error",
        title: t("notifyShotUpdateFailedTitle"),
        description: t("notifyShotUpdateFailedDescription"),
      })
    },
  })

  const deleteShotMutation = useMutation({
    mutationFn: async (shotId: string) => {
      if (!clients) {
        throw new Error("API client is not ready")
      }
      await deleteShotRequest(clients, shotId)
      return shotId
    },
    onMutate: async (shotId: string) => {
      setPendingDeleteId(shotId)
      await queryClient.cancelQueries({ queryKey: ["scene", sceneId] })
      const previousScene = queryClient.getQueryData(["scene", sceneId])
      if (previousScene && typeof previousScene === "object") {
        const record = previousScene as { scene?: { shots?: UiShot[] } }
        if (record.scene?.shots) {
          const nextShots = record.scene.shots.filter((shot) => shot.id !== shotId)
          queryClient.setQueryData(["scene", sceneId], {
            ...record,
            scene: { ...record.scene, shots: nextShots },
          })
        }
      }
      return { previousScene }
    },
    onError: (error, _shotId, context) => {
      console.error(error)
      if (context?.previousScene) {
        queryClient.setQueryData(["scene", sceneId], context.previousScene)
      }
      pushNotification({
        kind: "error",
        title: t("notifyShotDeleteFailedTitle"),
        description: t("notifyShotDeleteFailedDescription"),
      })
    },
    onSuccess: (shotId) => {
      if (selectedShotId === shotId) {
        setSelectedShotId(orderedShots.find((shot) => shot.id !== shotId)?.id ?? "")
      }
      setLocalCustomShots((previous) => {
        if (!previous.has(shotId)) return previous
        const next = new Set(previous)
        next.delete(shotId)
        return next
      })
      invalidateShotQueries()
      pushNotification({
        kind: "success",
        title: t("notifyShotDeletedTitle"),
        description: t("notifyShotDeletedDescription"),
      })
    },
    onSettled: () => {
      setPendingDeleteId(null)
    },
  })

  const frameByGeneration = useMemo(() => {
    const map = new Map<string, string>()
    ;(framesQuery.data ?? []).forEach((frame) => {
      if (frame.generationId) {
        map.set(frame.generationId, frame.id)
      }
    })
    return map
  }, [framesQuery.data])

  const commentsQuery = useQuery({
    queryKey: ["frameComments", commentFrameId],
    queryFn: async () => {
      if (!clients || !commentFrameId) return []
      return listFrameComments(clients, commentFrameId)
    },
    enabled: Boolean(clients && commentFrameId),
  })

  useEffect(() => {
    if (!commentFrameId || !commentsQuery.data) return
    setCommentCounts((previous) => ({
      ...previous,
      [commentFrameId]: commentsQuery.data.length,
    }))
  }, [commentFrameId, commentsQuery.data])

  const currentComments = commentsQuery.data ?? []

  useEffect(() => {
    if (sceneGenerations.length === 0) {
      setSelectedGenerationId(null)
      return
    }
    setSelectedGenerationId((previous) => {
      if (previous && sceneGenerations.some((item) => item.id === previous)) {
        return previous
      }
      const desiredQuality = FIDELITY_TO_UI_QUALITY[selectedStyle] ?? "ok"
      const preferred = sceneGenerations.find((item) => item.quality === desiredQuality)
      return (preferred ?? sceneGenerations[0]).id
    })
  }, [sceneGenerations, selectedStyle])

  const generation = sceneGenerations.find((item) => item.id === selectedGenerationId) ?? null
  const isImageLoading =
    generationsQuery.isLoading || (generationsQuery.isFetching && !generation) || isRequesting

  const commentCount = useCallback(
    (generationId: string) => {
      const frameId = frameByGeneration.get(generationId)
      if (!frameId) return 0
      return commentCounts[frameId] ?? 0
    },
    [commentCounts, frameByGeneration],
  )

  const currentCommentGeneration = commentGenerationId
    ? (sceneGenerations.find((item) => item.id === commentGenerationId) ?? null)
    : null

  const selectedShot = orderedShots.find((shot) => shot.id === selectedShotId) ?? orderedShots[0]
  const selectedIndex = selectedShot
    ? orderedShots.findIndex((shot) => shot.id === selectedShot.id)
    : -1
  const canGoPrevious = selectedIndex > 0
  const canGoNext = selectedIndex > -1 && selectedIndex < orderedShots.length - 1
  const editorShot = shotEditorShotId
    ? (orderedShots.find((shot) => shot.id === shotEditorShotId) ?? null)
    : null
  const selectionSummary =
    selectedShotIds.length > 0
      ? t("generationSelectionCount").replace("{{count}}", String(selectedShotIds.length))
      : t("generationSelectionEmpty")

  // Get frame image for selected shot
  const availableImageStyles = imageStylesQuery.data?.styles ?? []
  const availableQualityProfiles = imageStylesQuery.data?.qualityProfiles ?? []

  const selectedShotFrame = useMemo(() => {
    if (!selectedShot) return null
    const frames = (framesQuery.data ?? []).map(toUiFrame)
    return frames.find((frame) => frame.index === selectedShot.index) ?? null
  }, [selectedShot, framesQuery.data])

  const selectedShotFrameImage = selectedShotFrame?.imageUrl ?? null

  const qualityProfilesById = useMemo(() => {
    const map = new Map<string, QualityProfile>()
    availableQualityProfiles.forEach((profile) => {
      map.set(profile.id, profile)
    })
    return map
  }, [availableQualityProfiles])

  useEffect(() => {
    const profileId = UI_QUALITY_TO_PROFILE_ID[generationQuality] ?? "color"
    const defaultGuidance = qualityProfilesById.get(profileId)?.trueCfgScale ?? 5
    setGenerationGuidance(defaultGuidance)
  }, [generationQuality, qualityProfilesById])

  const qualityDescriptions = useMemo(() => {
    const describe = (quality: UiQuality, fallbackKey: string) => {
      const profileId = UI_QUALITY_TO_PROFILE_ID[quality]
      const profile = qualityProfilesById.get(profileId)
      if (!profile) {
        return t(fallbackKey)
      }
      const segments: string[] = []
      const details = profile.description?.trim()
      if (details) segments.push(details)
      if (profile.width > 0 && profile.height > 0) {
        segments.push(`${profile.width}×${profile.height}px`)
      }
      if (profile.num_inference_steps > 0) {
        segments.push(`${profile.num_inference_steps} steps`)
      }
      return segments.length > 0 ? segments.join(" • ") : t(fallbackKey)
    }

    return {
      bad: describe("bad", "styleSketchDesc"),
      ok: describe("ok", "styleStandardDesc"),
      great: describe("great", "stylePremiumDesc"),
      unset: "",
    }
  }, [qualityProfilesById, t])

  const orderedShotIds = useMemo(() => orderedShots.map((shot) => shot.id), [orderedShots])

  const generationJobsForScene = useMemo(() => {
    const jobs = generationJobsQuery.data ?? []
    return jobs
      .filter((job) =>
        [
          JobType.JOB_TYPE_IMAGE_SKETCH,
          JobType.JOB_TYPE_IMAGE_COLOR,
          JobType.JOB_TYPE_IMAGE_FINAL,
        ].includes(job.jobType),
      )
      .map((job) => ({
        job,
        metadata: parseGenerationJobMetadata(job.metadata),
      }))
      .filter((item) => item.metadata?.sceneId === sceneId)
  }, [generationJobsQuery.data, sceneId])

  const sortedGenerationJobs = useMemo(() => {
    return [...generationJobsForScene].sort((a, b) => {
      const left = new Date(a.job.createdAt ?? 0).getTime()
      const right = new Date(b.job.createdAt ?? 0).getTime()
      return right - left
    })
  }, [generationJobsForScene])

  const activeGenerationJob = useMemo(() => {
    return (
      sortedGenerationJobs.find((item) =>
        [JobStatus.JOB_STATUS_PENDING, JobStatus.JOB_STATUS_RUNNING].includes(item.job.status),
      ) ?? null
    )
  }, [sortedGenerationJobs])

  const jobParamsByQuality = useMemo(() => {
    const map = new Map<UiQuality, GenerationJobMetadata>()
    sortedGenerationJobs.forEach((item) => {
      if (
        item.job.status === JobStatus.JOB_STATUS_SUCCEEDED &&
        item.metadata?.quality &&
        !map.has(item.metadata.quality)
      ) {
        map.set(item.metadata.quality, item.metadata)
      }
    })
    return map
  }, [sortedGenerationJobs])

  const activeShotOrder = useMemo(() => {
    if (!activeGenerationJob?.metadata) return []
    const totalShots =
      activeGenerationJob.metadata.totalShots > 0
        ? activeGenerationJob.metadata.totalShots
        : orderedShotIds.length
    return resolveShotOrder(activeGenerationJob.metadata.shotIds, orderedShotIds, totalShots)
  }, [activeGenerationJob, orderedShotIds])

  const activeShotIdSet = useMemo(() => new Set(activeShotOrder), [activeShotOrder])

  const activeShotProgress = useMemo(() => {
    if (!activeGenerationJob) return {}
    return buildShotProgressMap(activeShotOrder, activeGenerationJob.job.progress)
  }, [activeGenerationJob, activeShotOrder])

  const activeJobSummary = useMemo(() => {
    if (!activeGenerationJob) return null
    const totalShots =
      activeShotOrder.length ||
      activeGenerationJob.metadata?.totalShots ||
      orderedShotIds.length ||
      0
    const summary = summarizeShotProgress(totalShots, activeGenerationJob.job.progress)
    return {
      totalShots,
      completedShots: Math.min(totalShots, summary.completedShots),
      percent: summary.percentage,
      metadata: activeGenerationJob.metadata,
    }
  }, [activeGenerationJob, activeShotOrder, orderedShotIds])

  const historyEntries = useMemo((): HistoryEntry[] => {
    const entries: HistoryEntry[] = sceneGenerations.map((item) => ({
      id: item.id,
      label: t(QUALITY_LABEL_KEYS[item.quality]),
      status: "done" as const,
      generation: item,
      params: buildHistoryParams(jobParamsByQuality.get(item.quality)),
    }))

    if (activeGenerationJob) {
      const fallbackQuality = FIDELITY_TO_UI_QUALITY[selectedStyle] ?? "ok"
      const runningQuality = activeGenerationJob.metadata?.quality ?? fallbackQuality
      const fallbackParams = {
        seed: parseSeedFromString(generationSeed),
        guidance: typeof generationGuidance === "number" ? generationGuidance : undefined,
        negativePrompt: generationNegativePrompt.trim() || undefined,
      }
      entries.unshift({
        id: activeGenerationJob.job.id,
        label: t(QUALITY_LABEL_KEYS[runningQuality]),
        status: "running",
        generation: null,
        params: buildHistoryParams(activeGenerationJob.metadata, fallbackParams),
        progressPercent:
          activeJobSummary?.percent ?? Math.min(100, activeGenerationJob.job.progress),
        totalShots: activeJobSummary?.totalShots,
        completedShots: activeJobSummary?.completedShots,
      })
    } else if (isRequesting) {
      const pendingLabel = t(QUALITY_LABEL_KEYS[FIDELITY_TO_UI_QUALITY[selectedStyle] ?? "ok"])
      entries.unshift({
        id: "pending",
        label: pendingLabel,
        status: "running",
        generation: null,
        params: buildHistoryParams(undefined, {
          seed: parseSeedFromString(generationSeed),
          guidance: typeof generationGuidance === "number" ? generationGuidance : undefined,
          negativePrompt: generationNegativePrompt.trim() || undefined,
        }),
      })
    }
    return entries
  }, [
    activeGenerationJob,
    activeJobSummary,
    generationGuidance,
    generationNegativePrompt,
    generationSeed,
    isRequesting,
    jobParamsByQuality,
    sceneGenerations,
    selectedStyle,
    t,
  ])

  type GenerationRequestOptions = {
    qualityLevel: number
    styleId?: string
    shotIds?: string[]
    regenerateExisting?: boolean
  }

  const startGenerationRequest = async ({
    qualityLevel,
    styleId,
    shotIds,
    regenerateExisting: regenerateFlag,
  }: GenerationRequestOptions) => {
    if (!clients || !taskId || !sceneId) {
      throw new Error("API client is not ready")
    }
    const seedNumeric = parseSeedFromString(generationSeed)
    const seedPayload = seedNumeric ? BigInt(seedNumeric) : BigInt(0)
    const guidanceValue = typeof generationGuidance === "number" ? generationGuidance : 0
    const negativePromptValue = generationNegativePrompt.trim()
    setIsRequesting(true)
    try {
      // @ts-expect-error - TypeScript inference issue with generated client types
      await clients.task.requestGeneration({
        taskId,
        sceneId,
        quality: qualityLevel,
        style: styleId ?? "",
        shotIds: shotIds ?? [],
        regenerateExisting: regenerateFlag ?? false,
        negativePrompt: negativePromptValue,
        seed: seedPayload,
        guidance: guidanceValue,
      })
      queryClient.invalidateQueries({ queryKey: ["generations", taskId] })
      queryClient.invalidateQueries({ queryKey: ["frames", sceneId] })
      // Notifications are handled by backend
    } catch {
      // Notifications are handled by backend
    } finally {
      setIsRequesting(false)
    }
  }

  const handleRegenerateStoryboard = async () => {
    if (!clients || !sceneId || !normalizedScene) return
    setIsRequesting(true)
    try {
      await generateStoryboard(clients, {
        sceneId,
        desiredShots: 0,
        persistEntities: true,
        characters: normalizedScene.characters,
        locations: normalizedScene.locations,
        props: normalizedScene.props,
        tone: normalizedScene.tone,
        visualStyle: normalizedScene.visualStyle,
        timeOfDay: normalizedScene.timeOfDay,
      })
      queryClient.invalidateQueries({ queryKey: ["scene", sceneId] })
      queryClient.invalidateQueries({ queryKey: ["scenes", taskId] })
      queryClient.invalidateQueries({ queryKey: ["sceneProcessingStatus", sceneId] })
      // Notifications are handled by backend
    } catch (error: unknown) {
      console.error(error)
      // Show notification for 504 Gateway Timeout errors
      if (isGatewayTimeoutError(error)) {
        pushNotification({
          code: `storyboard-timeout:${sceneId}`,
          kind: "error",
          title: t("notifyStoryboardTimeoutTitle"),
          description: t("notifyStoryboardTimeoutDescription"),
          persistent: false,
          autoDismissMs: 10_000,
        })
      }
      // Notifications are handled by backend for other errors
    } finally {
      setIsRequesting(false)
    }
  }

  const handleRegenerateShot = async (shotId: string) => {
    if (!clients || !sceneId || !normalizedScene) return
    const shot = orderedShots.find((s) => s.id === shotId)
    if (!shot) return
    setPendingRegenerationId(shotId)
    try {
      await generateStoryboard(clients, {
        sceneId,
        desiredShots: 1,
        persistEntities: true,
        characters: shot.characters.length > 0 ? shot.characters : normalizedScene.characters,
        locations: shot.locations.length > 0 ? shot.locations : normalizedScene.locations,
        props: shot.props.length > 0 ? shot.props : normalizedScene.props,
        tone: shot.tone || normalizedScene.tone,
        visualStyle: shot.visualStyle || normalizedScene.visualStyle,
        timeOfDay: shot.timeOfDay || normalizedScene.timeOfDay,
      })
      invalidateShotQueries()
      pushNotification({
        kind: "info",
        title: t("notifyShotRegeneratingTitle"),
        description: t("notifyShotRegeneratingDescription"),
      })
    } catch (error) {
      console.error(error)
      if (isGatewayTimeoutError(error)) {
        pushNotification({
          code: `storyboard-timeout:${sceneId}:${shotId}`,
          kind: "error",
          title: t("notifyStoryboardTimeoutTitle"),
          description: t("notifyStoryboardTimeoutDescription"),
          persistent: false,
          autoDismissMs: 10_000,
        })
      }
    } finally {
      setPendingRegenerationId(null)
    }
  }

  const handleUseStoryboard = async () => {
    if (!clients || !taskId || !sceneId) return
    try {
      await selectScene(clients, taskId, sceneId)
      // Notifications are handled by backend
      queryClient.invalidateQueries({ queryKey: ["task", taskId] })
      queryClient.invalidateQueries({ queryKey: ["scenes", taskId] })
      navigate(`/storyboard/${id}`)
    } catch (error) {
      console.error(error)
      // Notifications are handled by backend
    }
  }

  const handleRepeatGeneration = (quality: UiQuality) => {
    const level = UI_QUALITY_TO_PROTO[quality] ?? UI_QUALITY_TO_PROTO.ok
    startGenerationRequest({ qualityLevel: level })
  }

  const handleCopyLink = async (url: string) => {
    if (!url) return
    try {
      if (navigator?.clipboard?.writeText) {
        await navigator.clipboard.writeText(url)
      } else {
        const textarea = document.createElement("textarea")
        textarea.value = url
        textarea.style.position = "fixed"
        textarea.style.opacity = "0"
        document.body.appendChild(textarea)
        textarea.focus()
        textarea.select()
        document.execCommand("copy")
        document.body.removeChild(textarea)
      }
      // Notifications are handled by backend
    } catch (error) {
      console.error(error)
      // Notifications are handled by backend
    }
  }

  const handleCommentGeneration = (generationId: string) => {
    const frameId = frameByGeneration.get(generationId)
    if (!frameId) {
      // Notifications are handled by backend
      return
    }
    setCommentGenerationId(generationId)
    setCommentFrameId(frameId)
    setCommentDraft("")
  }

  const handleDownloadExportArtifact = async (job: UiExportJob) => {
    if (!clients) return
    setDownloadingExportId(job.id)
    try {
      const reply = await downloadExport(clients, job.id)
      const targetUrl = reply.downloadUrl || job.artifactUrl
      if (!targetUrl) {
        return
      }
      const anchor = document.createElement("a")
      const extension = job.format === "zip" ? "zip" : "pdf"
      anchor.href = targetUrl
      anchor.download = `scene-${sceneId}-${job.id}.${extension}`
      document.body.appendChild(anchor)
      anchor.click()
      document.body.removeChild(anchor)
    } catch (error) {
      console.error(error)
    } finally {
      setDownloadingExportId(null)
    }
  }

  const handleOpenExportPdf = async (job: UiExportJob) => {
    if (!clients || job.format !== "pdf") return
    setDownloadingExportId(job.id)
    try {
      const reply = await downloadExport(clients, job.id)
      const targetUrl = reply.downloadUrl || job.artifactUrl
      if (!targetUrl) return
      window.open(targetUrl, "_blank", "noopener,noreferrer")
    } catch (error) {
      console.error(error)
    } finally {
      setDownloadingExportId(null)
    }
  }

  const handleOpenGenerationDialog = () => {
    const initialQualityKey = FIDELITY_TO_UI_QUALITY[selectedStyle] ?? "ok"
    setGenerationQuality(initialQualityKey)
    setGenerationScope(selectedShotIds.length > 0 ? "selected" : "all")
    setGenerationStyleId(selectedShot?.visualStyle || normalizedScene?.visualStyle || "")
    setRegenerateExisting(Boolean(selectedShotFrameImage))
    setIsGenerationDialogOpen(true)
  }

  const handleGenerationSubmit = async () => {
    const qualityLevel = UI_QUALITY_TO_PROTO[generationQuality] ?? UI_QUALITY_TO_PROTO.ok
    const shotIds = generationScope === "selected" ? Array.from(new Set(selectedShotIds)) : []
    if (generationScope === "selected" && shotIds.length === 0) {
      return
    }
    try {
      await startGenerationRequest({
        qualityLevel,
        styleId: generationStyleId || undefined,
        shotIds,
        regenerateExisting,
      })
      setIsGenerationDialogOpen(false)
    } catch (error) {
      console.error(error)
    }
  }

  const handleToggleShotSelection = (shotId: string) => {
    setSelectedShotIds((previous) =>
      previous.includes(shotId) ? previous.filter((id) => id !== shotId) : [...previous, shotId],
    )
  }

  const handleClearShotSelection = () => {
    setSelectedShotIds([])
  }

  const handleSelectShot = (shotId: string) => {
    setSelectedShotId(shotId)
  }

  const handleCreateShot = () => {
    setShotEditorMode("create")
    setShotEditorShotId(null)
    setShotEditorInsertAfter(selectedShotId || null)
    setIsShotEditorOpen(true)
  }

  const handleEditShot = (shotId: string) => {
    setShotEditorMode("edit")
    setShotEditorShotId(shotId)
    setShotEditorInsertAfter(null)
    setIsShotEditorOpen(true)
  }

  const handleDeleteShot = (shotId: string) => {
    if (pendingDeleteId) return
    const confirmed = window.confirm(t("shotDeleteConfirm") ?? "Удалить шот?")
    if (!confirmed) {
      return
    }
    deleteShotMutation.mutate(shotId)
  }

  const handleSubmitShot = (form: ShotEditorForm) => {
    if (shotEditorMode === "create") {
      createShotMutation.mutate(form)
      return
    }
    updateShotMutation.mutate(form)
  }

  const handleSaveComment = async () => {
    if (!commentGenerationId || !commentDraft.trim() || !clients) return
    const frameId = commentFrameId ?? frameByGeneration.get(commentGenerationId)
    if (!frameId) {
      // Notifications are handled by backend
      return
    }
    try {
      await createFrameComment(clients, frameId, commentDraft.trim(), t("youLabel") ?? "")
      setCommentDraft("")
      // Notifications are handled by backend
      queryClient.invalidateQueries({ queryKey: ["frameComments", frameId] })
    } catch (error) {
      console.error(error)
      // Notifications are handled by backend
    }
  }

  const handleDeleteComment = async (commentId: string) => {
    if (!commentFrameId || !clients) return
    try {
      await deleteFrameComment(clients, commentId)
      // Notifications are handled by backend
      queryClient.invalidateQueries({ queryKey: ["frameComments", commentFrameId] })
    } catch (error) {
      console.error(error)
      // Notifications are handled by backend
    }
  }

  const handleNavigateShot = useCallback(
    (direction: "previous" | "next") => {
      if (!selectedShot) return
      const currentIndex = orderedShots.findIndex((shot) => shot.id === selectedShot.id)
      if (currentIndex === -1) return
      if (direction === "previous" && currentIndex > 0) {
        setSelectedShotId(orderedShots[currentIndex - 1]?.id ?? selectedShot.id)
      }
      if (direction === "next" && currentIndex < orderedShots.length - 1) {
        setSelectedShotId(orderedShots[currentIndex + 1]?.id ?? selectedShot.id)
      }
    },
    [orderedShots, selectedShot],
  )

  useEffect(() => {
    const handleKeydown = (event: KeyboardEvent) => {
      if (event.key === "ArrowLeft") {
        event.preventDefault()
        handleNavigateShot("previous")
      }
      if (event.key === "ArrowRight") {
        event.preventDefault()
        handleNavigateShot("next")
      }
    }
    window.addEventListener("keydown", handleKeydown)
    return () => window.removeEventListener("keydown", handleKeydown)
  }, [handleNavigateShot])

  const [isCreatingExport, setIsCreatingExport] = useState(false)
  const canExportSelected = Boolean(generation)

  const handleCreateExportJob = async (
    format: UiExportFormat,
    scope: UiExportScope,
    qualityPercent: number,
  ) => {
    if (!clients || !taskId || !sceneId) {
      // Notifications are handled by backend
      return
    }
    setPreferredExportFormat(format)
    const mappedScope = scope === "selected" ? "scene" : scope
    setIsCreatingExport(true)
    if (scope === "selected") {
      const frameId = generation ? frameByGeneration.get(generation.id) : null
      if (!frameId) {
        // Notifications are handled by backend
        setIsCreatingExport(false)
        return
      }
      try {
        await createExportJobRequest(clients, {
          taskId,
          sceneId,
          frameIds: [frameId],
          format: EXPORT_FORMAT_TO_ENUM[format],
          scope: EXPORT_SCOPE_TO_ENUM[scope],
          quality: qualityPercentToLevel(qualityPercent),
        })
        // Notifications are handled by backend
        queryClient.invalidateQueries({ queryKey: ["exportJobs", taskId, sceneId] })
      } catch (error) {
        console.error(error)
        // Notifications are handled by backend
      } finally {
        setIsCreatingExport(false)
      }
      return
    }

    try {
      await createExportJobRequest(clients, {
        taskId,
        sceneId,
        format: EXPORT_FORMAT_TO_ENUM[format],
        scope: EXPORT_SCOPE_TO_ENUM[mappedScope],
        quality: qualityPercentToLevel(qualityPercent),
      })
      // Notifications are handled by backend
      queryClient.invalidateQueries({ queryKey: ["exportJobs", taskId, sceneId] })
    } catch (error) {
      console.error(error)
      // Notifications are handled by backend
    } finally {
      setIsCreatingExport(false)
    }
  }

  const styleOptions = useStyleOptions()

  if (!clients) {
    return (
      <div className="min-h-screen bg-slate-50">
        <Header />
        <main className="flex min-h-[70vh] items-center justify-center px-4 text-center text-sm text-muted-foreground">
          {t("apiConnecting")}
        </main>
        <ExportDialog
          open={isExportDialogOpen}
          onOpenChange={setIsExportDialogOpen}
          onSubmit={({ format, scope, quality }) => handleCreateExportJob(format, scope, quality)}
          availableScopes={canExportSelected ? ["scene", "selected"] : ["scene"]}
          isSubmitting={isCreatingExport}
          initialFormat={preferredExportFormat}
          jobs={exportJobs}
          onDownload={handleDownloadExportArtifact}
          onCopyLink={handleCopyLink}
          onOpenPdf={handleOpenExportPdf}
          downloadingJobId={downloadingExportId}
        />
      </div>
    )
  }

  return (
    <div className="min-h-screen bg-slate-50">
      <Header />

      <main className="mx-auto flex w-full max-w-7xl flex-col gap-6 px-4 py-10 lg:px-8 lg:py-14">
        <button
          type="button"
          onClick={() => navigate(-1)}
          className="inline-flex w-fit items-center gap-2 text-sm text-muted-foreground transition-colors hover:text-foreground"
        >
          <ArrowLeft className="h-4 w-4" strokeWidth={2} />
          {t("backToStoryboards")}
        </button>

        {!normalizedScene ? (
          <div className="rounded-2xl border border-dashed border-border/70 bg-white/80 p-10 text-center text-sm text-muted-foreground">
            {t("sceneNotFound")}
          </div>
        ) : (
          <div className="space-y-6">
            <section className="rounded-2xl border border-border/60 bg-white p-5 shadow-sm">
              <div className="flex flex-col gap-6 lg:flex-row lg:items-start lg:justify-between">
                <div className="flex-1">
                  <SceneHeader scene={normalizedScene} shotCount={orderedShots.length} t={t} />
                </div>

                <div className="flex flex-col gap-3 lg:items-end">
                  <QualitySelector
                    options={styleOptions}
                    selected={selectedStyle}
                    onSelect={setSelectedStyle}
                  />
                  <ActionsBar
                    onRegenerate={handleRegenerateStoryboard}
                    onUseStoryboard={handleUseStoryboard}
                    onRequestGeneration={handleOpenGenerationDialog}
                    onOpenExport={() => setIsExportDialogOpen(true)}
                    isRequesting={isRequesting}
                    hasGeneration={Boolean(generation)}
                    t={t}
                  />
                </div>
              </div>
            </section>

            {sceneGenerations.length > 0 && (
              <section className="rounded-2xl border border-border/60 bg-white p-5 shadow-sm">
                <button
                  type="button"
                  onClick={() => setIsGenerationHistoryOpen(!isGenerationHistoryOpen)}
                  className="flex w-full items-center justify-between text-left"
                >
                  <div>
                    <h2 className="text-sm font-semibold uppercase tracking-[0.3em] text-muted-foreground">
                      {t("generationHistoryTitle")}
                    </h2>
                    <p className="text-xs text-muted-foreground">
                      {sceneGenerations.length} {t("sceneGenerations")}
                    </p>
                  </div>
                  <X
                    className={`h-5 w-5 text-muted-foreground transition-transform ${
                      isGenerationHistoryOpen ? "rotate-0" : "rotate-45"
                    }`}
                    strokeWidth={2}
                  />
                </button>
                {isGenerationHistoryOpen && (
                  <div className="mt-4 grid gap-6 lg:grid-cols-[minmax(0,1fr),320px]">
                    <GenerationGallery
                      generations={sceneGenerations}
                      selectedId={selectedGenerationId}
                      onSelect={setSelectedGenerationId}
                      onComment={handleCommentGeneration}
                      onCopyLink={handleCopyLink}
                      commentCount={commentCount}
                      t={t}
                    />
                    {historyEntries.length > 0 && (
                      <GenerationHistory
                        entries={historyEntries}
                        onRepeat={handleRepeatGeneration}
                        t={t}
                      />
                    )}
                  </div>
                )}
              </section>
            )}

            <section className="grid gap-6 xl:grid-cols-[340px,1fr] items-stretch">
              <ShotTimeline
                shots={orderedShots}
                selectedId={selectedShotId}
                selectedShotIds={selectedShotIds}
                onToggleSelection={handleToggleShotSelection}
                onClearSelection={selectedShotIds.length > 0 ? handleClearShotSelection : undefined}
                onSelect={handleSelectShot}
                onCreateShot={handleCreateShot}
                onEdit={handleEditShot}
                onDelete={handleDeleteShot}
                onRegenerate={handleRegenerateShot}
                shotProgress={activeShotProgress}
                activeShotIds={activeShotIdSet}
                customShotIds={localCustomShots}
                pendingRegenerationId={pendingRegenerationId}
                pendingDeleteId={pendingDeleteId}
                disableCreate={createShotMutation.isPending || updateShotMutation.isPending}
                t={t}
              />

              <div className="space-y-6">
                <ShotPreview
                  shot={selectedShot ?? null}
                  shots={orderedShots}
                  selectedIndex={selectedIndex}
                  frameImage={selectedShotFrameImage}
                  onSelect={handleSelectShot}
                  onNavigate={handleNavigateShot}
                  canGoPrevious={canGoPrevious}
                  canGoNext={canGoNext}
                  isImageLoading={isImageLoading}
                  t={t}
                />

                {(shotAuditEvents.length > 0 || sceneAuditEvents.length > 0) && (
                  <AuditHistory
                    shotEvents={shotAuditEvents}
                    sceneEvents={sceneAuditEvents}
                    shotSelected={Boolean(selectedShot)}
                    isLoadingShot={shotAuditQuery.isLoading}
                    isLoadingScene={sceneAuditQuery.isLoading}
                    t={t}
                  />
                )}
              </div>
            </section>
          </div>
        )}
      </main>

      <Dialog
        open={isGenerationDialogOpen}
        onOpenChange={(open) => setIsGenerationDialogOpen(open)}
      >
        <DialogContent className="max-w-3xl space-y-6 lg:max-w-4xl">
          <DialogHeader>
            <DialogTitle>{t("generationDialogTitle")}</DialogTitle>
            <p className="text-sm text-muted-foreground">{t("generationStyleHelper")}</p>
          </DialogHeader>
          <div className="space-y-5">
            <div className="grid gap-5 md:grid-cols-[1.2fr,1fr]">
              <div className="space-y-5">
                <section className="rounded-2xl border border-border/60 bg-white px-4 py-3">
                  <p className="text-sm font-medium text-foreground">
                    {t("generationQualityLabel")}
                  </p>
                  <div className="mt-3 space-y-2">
                    {(["bad", "ok", "great"] as UiQuality[]).map((quality) => (
                      <label
                        key={quality}
                        className={`flex cursor-pointer items-start gap-3 rounded-2xl px-4 py-3 transition ${
                          generationQuality === quality ? "bg-foreground/5" : ""
                        }`}
                      >
                        <input
                          type="radio"
                          name="generation-quality"
                          value={quality}
                          checked={generationQuality === quality}
                          onChange={() => setGenerationQuality(quality)}
                          className="mt-1"
                        />
                        <div>
                          <p className="text-sm font-semibold">{t(QUALITY_LABEL_KEYS[quality])}</p>
                          <p className="text-xs text-muted-foreground">
                            {qualityDescriptions[quality]}
                          </p>
                        </div>
                      </label>
                    ))}
                  </div>
                </section>

                <section className="rounded-2xl border border-border/60 bg-white px-4 py-3">
                  <p className="text-sm font-medium text-foreground">
                    {t("generationShotScopeLabel")}
                  </p>
                  <div className="mt-3 space-y-2">
                    <label
                      className={`flex items-start gap-3 rounded-2xl border border-border/60 px-4 py-3 text-sm ${
                        selectedShotIds.length === 0 ? "opacity-60" : "cursor-pointer"
                      }`}
                    >
                      <input
                        type="radio"
                        name="generation-scope"
                        value="selected"
                        checked={generationScope === "selected"}
                        onChange={() => setGenerationScope("selected")}
                        disabled={selectedShotIds.length === 0}
                        className="mt-1"
                      />
                      <div>
                        <p className="font-semibold">{t("generationScopeSelected")}</p>
                        <p className="text-xs text-muted-foreground">{selectionSummary}</p>
                      </div>
                    </label>
                    <label className="flex cursor-pointer items-start gap-3 rounded-2xl border border-border/60 px-4 py-3 text-sm">
                      <input
                        type="radio"
                        name="generation-scope"
                        value="all"
                        checked={generationScope === "all" || !selectedShot}
                        onChange={() => setGenerationScope("all")}
                        className="mt-1"
                      />
                      <div>
                        <p className="font-semibold">{t("generationScopeAll")}</p>
                        <p className="text-xs text-muted-foreground">
                          {t("generationScopeHelper")}
                        </p>
                      </div>
                    </label>
                  </div>
                </section>
              </div>
              <div className="space-y-5">
                <section className="rounded-2xl border border-border/60 bg-white px-4 py-3">
                  <p className="text-sm font-medium text-foreground">{t("generationStyleLabel")}</p>
                  <select
                    value={generationStyleId}
                    onChange={(event) => setGenerationStyleId(event.target.value)}
                    disabled={imageStylesQuery.isLoading}
                    className="mt-3 w-full rounded-xl border border-border/60 bg-white px-3 py-2 text-sm text-foreground"
                  >
                    <option value="">{t("styleAuto")}</option>
                    {availableImageStyles.map((style) => (
                      <option key={style.id} value={style.id}>
                        {style.label}
                      </option>
                    ))}
                  </select>
                  {imageStylesQuery.isError && (
                    <p className="mt-2 text-xs text-destructive">
                      {t("generationStylesUnavailable")}
                    </p>
                  )}
                </section>

                <section className="flex items-center justify-between gap-4 rounded-2xl border border-border/60 bg-white px-4 py-3">
                  <div>
                    <label
                      htmlFor="regenerate-existing"
                      className="text-sm font-semibold text-foreground"
                    >
                      {t("generationRegenerateToggle")}
                    </label>
                    <p className="text-xs text-muted-foreground">{t("generationRegenerateHint")}</p>
                  </div>
                  <Switch
                    id="regenerate-existing"
                    checked={regenerateExisting}
                    onCheckedChange={setRegenerateExisting}
                  />
                </section>
              </div>
            </div>

            <section className="space-y-3 rounded-2xl border border-border/60 bg-white px-4 py-3">
              <div>
                <p className="text-sm font-semibold text-foreground">
                  {t("generationAdvancedTitle")}
                </p>
                <p className="text-xs text-muted-foreground">{t("generationAdvancedSubtitle")}</p>
              </div>
              <div className="grid gap-4 md:grid-cols-2">
                <div className="space-y-2">
                  <Label htmlFor="generation-seed" className="text-sm font-medium">
                    {t("generationSeedLabel")}
                  </Label>
                  <Input
                    id="generation-seed"
                    type="number"
                    min={1}
                    placeholder={t("generationSeedPlaceholder")}
                    value={generationSeed}
                    onChange={(event) => setGenerationSeed(event.target.value)}
                  />
                  <div className="flex flex-wrap gap-2 text-[0.65rem] text-muted-foreground">
                    <button
                      type="button"
                      onClick={() => setGenerationSeed("")}
                      className="underline-offset-2 hover:underline"
                    >
                      {t("generationSeedRandomButton")}
                    </button>
                    <button
                      type="button"
                      onClick={() =>
                        setGenerationSeed(String(Math.floor(Math.random() * 1_000_000)))
                      }
                      className="underline-offset-2 hover:underline"
                    >
                      {t("generationSeedRandomize")}
                    </button>
                  </div>
                </div>
                <div className="space-y-2">
                  <Label htmlFor="generation-guidance" className="text-sm font-medium">
                    {t("generationGuidanceLabel")}
                  </Label>
                  <Slider
                    id="generation-guidance"
                    value={[generationGuidance ?? 5]}
                    min={1}
                    max={15}
                    step={0.5}
                    onValueChange={(value) => setGenerationGuidance(value[0] ?? generationGuidance)}
                  />
                  <p className="text-xs text-muted-foreground">
                    {t("generationGuidanceValue").replace(
                      "{{value}}",
                      generationGuidance?.toFixed(1) ?? "—",
                    )}
                  </p>
                </div>
              </div>
              <div className="space-y-2">
                <Label htmlFor="generation-negative" className="text-sm font-medium">
                  {t("generationNegativePromptLabel")}
                </Label>
                <Textarea
                  id="generation-negative"
                  value={generationNegativePrompt}
                  onChange={(event) => setGenerationNegativePrompt(event.target.value)}
                  placeholder={t("generationNegativePromptPlaceholder")}
                />
                <p className="text-xs text-muted-foreground">
                  {t("generationNegativePromptHelper")}
                </p>
              </div>
            </section>
          </div>

          <DialogFooter className="flex flex-col gap-2 sm:flex-row sm:justify-end">
            <Button variant="outline" onClick={() => setIsGenerationDialogOpen(false)}>
              {t("cancel")}
            </Button>
            <Button
              onClick={handleGenerationSubmit}
              disabled={
                isRequesting || (generationScope === "selected" && selectedShotIds.length === 0)
              }
            >
              {isRequesting ? t("processingInProgress") : t("generationSubmit")}
            </Button>
          </DialogFooter>
        </DialogContent>
      </Dialog>

      <Dialog
        open={Boolean(commentGenerationId)}
        onOpenChange={(open) => {
          if (!open) {
            setCommentGenerationId(null)
            setCommentFrameId(null)
            setCommentDraft("")
          }
        }}
      >
        <DialogContent>
          <DialogHeader>
            <DialogTitle>{t("commentsTitle")}</DialogTitle>
            <p className="text-sm text-muted-foreground">
              {currentCommentGeneration
                ? t("commentsSubtitle").replace("{{id}}", currentCommentGeneration.id.slice(-4))
                : t("commentsSubtitle").replace("{{id}}", "")}
            </p>
          </DialogHeader>
          <div className="max-h-64 space-y-3 overflow-y-auto">
            {currentComments.length > 0 ? (
              currentComments.map((comment) => (
                <div
                  key={comment.id}
                  className="rounded-2xl border border-border/60 bg-white/95 p-3 text-sm text-muted-foreground"
                >
                  <div className="flex items-center justify-between text-xs text-muted-foreground/80">
                    <span className="font-medium text-foreground">{comment.author}</span>
                    <span>{new Date(comment.createdAt).toLocaleString()}</span>
                  </div>
                  <p className="mt-2 whitespace-pre-line text-sm text-foreground">{comment.text}</p>
                  <button
                    type="button"
                    onClick={() => commentGenerationId && handleDeleteComment(comment.id)}
                    className="mt-2 inline-flex items-center gap-1 text-xs text-muted-foreground transition hover:text-foreground"
                  >
                    <X className="h-3 w-3" strokeWidth={2} />
                    {t("deleteComment")}
                  </button>
                </div>
              ))
            ) : (
              <p className="rounded-2xl border border-dashed border-border/70 bg-white/80 p-3 text-sm text-muted-foreground">
                {t("commentsEmpty")}
              </p>
            )}
          </div>

          <div className="space-y-2">
            <Textarea
              value={commentDraft}
              onChange={(event) => setCommentDraft(event.target.value)}
              placeholder={t("commentPlaceholderFull")}
            />
            <p className="text-xs text-muted-foreground">{t("commentBackendHint")}</p>
          </div>
          <DialogFooter className="flex flex-col gap-2 sm:flex-row sm:justify-end">
            <Button
              type="button"
              variant="outline"
              onClick={() => {
                setCommentGenerationId(null)
                setCommentFrameId(null)
                setCommentDraft("")
              }}
            >
              {t("cancel")}
            </Button>
            <Button type="button" onClick={handleSaveComment} disabled={!commentDraft.trim()}>
              {t("addComment")}
            </Button>
          </DialogFooter>
        </DialogContent>
      </Dialog>

      <ShotEditorDialog
        open={isShotEditorOpen}
        mode={shotEditorMode}
        shot={shotEditorMode === "edit" ? editorShot : null}
        shots={orderedShots}
        insertAfterId={shotEditorMode === "create" ? shotEditorInsertAfter : null}
        onClose={resetShotEditorState}
        onSubmit={handleSubmitShot}
        isSubmitting={createShotMutation.isPending || updateShotMutation.isPending}
      />
      <ExportDialog
        open={isExportDialogOpen}
        onOpenChange={setIsExportDialogOpen}
        onSubmit={({ format, scope, quality }) => handleCreateExportJob(format, scope, quality)}
        availableScopes={canExportSelected ? ["scene", "selected"] : ["scene"]}
        isSubmitting={isCreatingExport}
        initialFormat={preferredExportFormat}
        jobs={exportJobs}
        onDownload={handleDownloadExportArtifact}
        onCopyLink={handleCopyLink}
        onOpenPdf={handleOpenExportPdf}
        downloadingJobId={downloadingExportId}
      />
    </div>
  )
}

export default ScenePreview
