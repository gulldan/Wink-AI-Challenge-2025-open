import type { Generation, QualityLevel, Scene, Shot, Status, Task } from "@/api/generated/types"
import {
  FrameJobStatus,
  FrameJobType,
  type Frame,
  type FrameJob,
  type FrameJobEvent,
} from "@/api/generated/proto/wink/v1/task_pb"
import type { ApiClients } from "@/api/client"

type TaskClient = ApiClients["task"]
type ApiExportJob = Awaited<ReturnType<TaskClient["createExportJob"]>>

export type UiQuality = "unset" | "bad" | "ok" | "great"

const QUALITY_MAP: Record<number, UiQuality> = {
  0: "unset",
  1: "bad",
  2: "ok",
  3: "great",
}

export const toUiQuality = (quality: QualityLevel): UiQuality => QUALITY_MAP[quality] ?? "unset"

export type UiStatus = "uploaded" | "parsed" | "ready" | "unknown"

const STATUS_MAP: Record<number, UiStatus> = {
  0: "unknown",
  1: "uploaded",
  2: "parsed",
  3: "ready",
}

export const toUiStatus = (status: Status): UiStatus => STATUS_MAP[status] ?? "unknown"

export type UiTask = {
  id: string
  filename: string
  status: UiStatus
  sourceUrl: string
  selectedSceneId: string
}

export const toUiTask = (task: Task): UiTask => ({
  id: task.id,
  filename: task.filename,
  status: toUiStatus(task.status),
  sourceUrl: task.sourceUrl,
  selectedSceneId: task.selectedSceneId,
})

const safeJsonParse = <T>(input: string | undefined, fallback: T): T => {
  if (!input) return fallback
  try {
    const parsed = JSON.parse(input) as unknown
    return (parsed as T) ?? fallback
  } catch (error) {
    console.warn("Failed to parse JSON payload", error)
    return fallback
  }
}

export type UiFrameMetadata = Record<string, unknown>

export type UiFrame = {
  id: string
  sceneId: string
  index: number
  generationId: string
  title: string
  description: string
  notes: string
  imageUrl: string
  previousImageUrl: string
  author: string
  metadata: UiFrameMetadata
  createdAt: string
  updatedAt: string
}

export const toUiFrame = (frame: Frame): UiFrame => ({
  id: frame.id,
  sceneId: frame.sceneId,
  index: frame.index,
  generationId: frame.generationId,
  title: frame.title,
  description: frame.description,
  notes: frame.notes,
  imageUrl: frame.imageUrl,
  previousImageUrl: frame.previousImageUrl,
  author: frame.author,
  metadata: safeJsonParse<UiFrameMetadata>(frame.metadata, {}),
  createdAt: frame.createdAt,
  updatedAt: frame.updatedAt,
})

export type UiScene = {
  id: string
  taskId: string
  index: number
  title: string
  text: string
  quality: UiQuality
  shots: UiShot[]
  characters: string[]
  locations: string[]
  props: string[]
  tone: string
  visualStyle: string
  timeOfDay: string
  entitiesVersion: number
}

export type UiShot = {
  id: string
  sceneId: string
  index: number
  description: string
  camera: string
  action: string
  notes: string
  characters: string[]
  locations: string[]
  props: string[]
  tone: string
  visualStyle: string
  timeOfDay: string
  shotDuration: number
  entitiesVersion: number
}

export const toUiShot = (shot: Shot): UiShot => ({
  id: shot.id,
  sceneId: shot.sceneId,
  index: shot.index,
  description: shot.description,
  camera: shot.camera,
  action: shot.action,
  notes: shot.notes,
  characters: shot.characters ?? [],
  locations: shot.locations ?? [],
  props: shot.props ?? [],
  tone: shot.tone ?? "",
  visualStyle: shot.visualStyle ?? "",
  timeOfDay: shot.timeOfDay ?? "",
  shotDuration: shot.shotDuration ?? 0,
  entitiesVersion: shot.entitiesVersion ?? 1,
})

export const toUiScene = (scene: Scene): UiScene => ({
  id: scene.id,
  taskId: scene.taskId,
  index: scene.index,
  title: scene.title,
  text: scene.text,
  quality: toUiQuality(scene.quality),
  shots: (scene.shots ?? []).map(toUiShot),
  characters: scene.characters ?? [],
  locations: scene.locations ?? [],
  props: scene.props ?? [],
  tone: scene.tone ?? "",
  visualStyle: scene.visualStyle ?? "",
  timeOfDay: scene.timeOfDay ?? "",
  entitiesVersion: scene.entitiesVersion ?? 1,
})

export type UiGeneration = {
  id: string
  taskId: string
  sceneId: string
  quality: UiQuality
  imageUrl: string
  storageKey: string
}

export const toUiGeneration = (generation: Generation): UiGeneration => ({
  id: generation.id,
  taskId: generation.taskId,
  sceneId: generation.sceneId,
  imageUrl: generation.imageUrl,
  storageKey: generation.storageKey,
  quality: toUiQuality(generation.quality),
})

export type UiFrameJobType = "unknown" | "edit" | "animate"
export type UiFrameJobStatus = "pending" | "running" | "succeeded" | "failed"

const FRAME_JOB_TYPE_MAP: Record<FrameJobType, UiFrameJobType> = {
  [FrameJobType.UNKNOWN]: "unknown",
  [FrameJobType.EDIT]: "edit",
  [FrameJobType.ANIMATE]: "animate",
}

const FRAME_JOB_STATUS_MAP: Record<FrameJobStatus, UiFrameJobStatus> = {
  [FrameJobStatus.UNKNOWN]: "pending",
  [FrameJobStatus.PENDING]: "pending",
  [FrameJobStatus.RUNNING]: "running",
  [FrameJobStatus.SUCCEEDED]: "succeeded",
  [FrameJobStatus.FAILED]: "failed",
}

export type UiFrameJobPayload = {
  prompt?: string
  addObjects?: string[]
  removeObjects?: string[]
  negativePrompt?: string
  seed?: number
  movement?: string
  duration?: string
  format?: string
  [key: string]: unknown
}

export type UiFrameJob = {
  id: string
  type: UiFrameJobType
  status: UiFrameJobStatus
  progress: number
  taskId: string
  sceneId: string
  generationId: string
  frameId: string
  author: string
  resultUrl: string
  artifactStorageKey: string
  error: string
  createdAt: string
  updatedAt: string
  payload: UiFrameJobPayload
}

export const toUiFrameJob = (job: FrameJob): UiFrameJob => ({
  id: job.id,
  type: FRAME_JOB_TYPE_MAP[job.jobType] ?? "unknown",
  status: FRAME_JOB_STATUS_MAP[job.status] ?? "pending",
  progress: job.progress ?? 0,
  taskId: job.taskId,
  sceneId: job.sceneId,
  generationId: job.generationId,
  frameId: job.frameId,
  author: job.author,
  resultUrl: job.resultUrl,
  artifactStorageKey: job.artifactStorageKey,
  error: job.error,
  createdAt: job.createdAt,
  updatedAt: job.updatedAt,
  payload: safeJsonParse<UiFrameJobPayload>(job.requestPayload, {}),
})

export type UiFrameJobEvent = {
  id: string
  jobId: string
  status: UiFrameJobStatus
  progress: number
  message: string
  createdAt: string
}

export const toUiFrameJobEvent = (event: FrameJobEvent): UiFrameJobEvent => ({
  id: event.id,
  jobId: event.jobId,
  status: FRAME_JOB_STATUS_MAP[event.status] ?? "pending",
  progress: event.progress ?? 0,
  message: event.message ?? "",
  createdAt: event.createdAt ?? "",
})

export type UiExportFormat = "pdf" | "zip" | "png"
export type UiExportScope = "task" | "scene" | "selected"
export type UiExportStatus = "pending" | "running" | "succeeded" | "failed" | "expired"

export type UiExportJob = {
  id: string
  taskId: string
  sceneId: string
  format: UiExportFormat
  scope: UiExportScope
  status: UiExportStatus
  progress: number
  quality: UiQuality
  frameIds: string[]
  artifactUrl: string
  updatedAt: string
  createdAt: string
  ttlSeconds: number
  error: string
}

const EXPORT_FORMAT_MAP: Record<number, UiExportFormat> = {
  1: "pdf",
  2: "zip",
  3: "png",
}

const EXPORT_SCOPE_MAP: Record<number, UiExportScope> = {
  1: "task",
  2: "scene",
  3: "selected",
}

const EXPORT_STATUS_MAP: Record<number, UiExportStatus> = {
  1: "pending",
  2: "running",
  3: "succeeded",
  4: "failed",
  5: "expired",
}

const mapExportFormat = (value: number | undefined): UiExportFormat =>
  EXPORT_FORMAT_MAP[Number(value)] ?? "pdf"

const mapExportScope = (value: number | undefined): UiExportScope =>
  EXPORT_SCOPE_MAP[Number(value)] ?? "scene"

const mapExportStatus = (value: number | undefined): UiExportStatus =>
  EXPORT_STATUS_MAP[Number(value)] ?? "pending"

export const toUiExportJob = (job: ApiExportJob): UiExportJob => ({
  id: job.id,
  taskId: job.taskId,
  sceneId: job.sceneId,
  format: mapExportFormat(job.format),
  scope: mapExportScope(job.scope),
  status: mapExportStatus(job.status),
  progress: job.progress ?? 0,
  quality: toUiQuality(job.quality),
  frameIds: job.frameIds ?? [],
  artifactUrl: job.artifactUrl ?? "",
  updatedAt: job.updatedAt ?? "",
  createdAt: job.createdAt ?? "",
  ttlSeconds: job.ttlSeconds ?? 0,
  error: job.error ?? "",
})
