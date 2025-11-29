import type { ApiClients } from "@/api/client"
import type { ListTasksRequest, ParseReply, Scene, Task, UploadResult } from "@/api/generated/types"
import {
  FrameJobStatus,
  FrameJobType,
  JobType,
  type BatchUpdateShotsReply,
  type FrameJob,
  type ListFrameJobEventsReply,
  type ListJobsReply,
  type ListNotificationsReply,
  type ListSceneAuditReply,
  type ListShotAuditReply,
  type MarkNotificationReadReply,
  type MarkAllNotificationsReadReply,
  type ReorderFramesRequest,
  type Shot,
  type ShotEntitiesPatch,
  type ShotScriptInput,
} from "@/api/generated/proto/wink/v1/task_pb"

const DEFAULT_CHUNK_SIZE = 512 * 1024
const MAX_CHUNK_SIZE = 2 * 1024 * 1024

const toNumber = (value: number | bigint | undefined): number | undefined => {
  if (typeof value === "bigint") {
    return Number(value)
  }

  return value
}

const readChunk = async (file: File, offset: number, size: number): Promise<Uint8Array> => {
  const slice = file.slice(offset, offset + size)
  const buffer = await slice.arrayBuffer()
  return new Uint8Array(buffer)
}

export type UploadAndParseResult = {
  upload: UploadResult
  parse: ParseReply
}

export type UploadPhaseUpdate =
  | {
      phase: "upload"
      uploadedBytes: number
      totalBytes: number
    }
  | {
      phase: "parsing"
      status: "pending" | "running" | "completed"
    }

export type UploadAndParseOptions = {
  signal?: AbortSignal
  onProgress?: (update: UploadPhaseUpdate) => void
}

export const uploadAndParse = async (
  clients: ApiClients,
  file: File,
  options?: UploadAndParseOptions,
): Promise<UploadAndParseResult> => {
  const { signal, onProgress } = options ?? {}
  const start = await clients.upload.startUpload({
    filename: file.name,
    contentType: file.type,
    sizeBytes: BigInt(file.size),
  })

  const uploadId = start.uploadId
  const recommendedChunkSize = toNumber(start.recommendedChunkSize)
  const chunkSize = Math.max(
    1,
    Math.min(recommendedChunkSize ?? DEFAULT_CHUNK_SIZE, MAX_CHUNK_SIZE),
  )
  const totalSize = file.size

  const abortOnError = async (error: unknown): Promise<never> => {
    try {
      await clients.upload.abortUpload({ uploadId })
    } catch (abortError) {
      console.warn("Failed to abort upload", abortError)
    }

    throw error
  }

  const throwIfAborted = () => {
    if (signal?.aborted) {
      const reason = signal.reason instanceof Error ? signal.reason : new DOMException("Aborted")
      throw reason
    }
  }

  const removeAbortListener = signal
    ? ((listener: () => void) => {
        signal.addEventListener("abort", listener)
        return () => signal.removeEventListener("abort", listener)
      })(() => {
        /* no-op listener so that AbortSignal is used */
      })
    : null

  let offset = 0

  try {
    onProgress?.({ phase: "upload", uploadedBytes: 0, totalBytes: totalSize })
    while (offset < totalSize) {
      throwIfAborted()
      const chunk = await readChunk(file, offset, chunkSize)
      const reply = await clients.upload.uploadChunk({
        uploadId,
        offset: BigInt(offset),
        data: chunk,
      })

      const nextOffset = toNumber(reply.nextOffset)
      const previousOffset = offset
      if (nextOffset !== undefined) {
        if (nextOffset < previousOffset) {
          throw new Error(
            `Upload offset moved backwards: server=${nextOffset} client=${previousOffset}`,
          )
        }
        offset = nextOffset
      } else {
        offset += chunk.length
      }

      onProgress?.({
        phase: "upload",
        uploadedBytes: Math.min(offset, totalSize),
        totalBytes: totalSize,
      })

      if (offset === previousOffset && !reply.completed) {
        throw new Error("Upload stalled: server did not advance offset")
      }

      if (reply.completed) {
        break
      }
    }
  } catch (error) {
    await abortOnError(error)
  } finally {
    removeAbortListener?.()
  }

  const uploadResult = await clients.upload.finishUpload({ uploadId })
  const taskId = uploadResult.id || uploadId
  const normalizedUpload: UploadResult = {
    ...uploadResult,
    id: taskId,
  }

  onProgress?.({ phase: "parsing", status: "running" })
  const parseResult = await clients.task.parseDocument({ taskId })
  onProgress?.({ phase: "parsing", status: "completed" })

  return { upload: normalizedUpload, parse: parseResult }
}

export const loadTask = async (clients: ApiClients, taskId: string): Promise<Task> =>
  clients.task.getTask({ taskId })

export const listTasks = async (
  clients: ApiClients,
  options?: Partial<ListTasksRequest>,
): Promise<Task[]> => {
  const reply = await clients.task.listTasks({
    limit: options?.limit ?? 50,
    offset: options?.offset ?? 0,
    onlyParsed: options?.onlyParsed ?? false,
  })
  return reply.tasks
}

export const loadScenes = async (clients: ApiClients, taskId: string): Promise<Scene[]> => {
  const reply = await clients.task.listScenes({ taskId })
  return reply.scenes
}

export const loadGenerations = async (clients: ApiClients, taskId: string) => {
  const reply = await clients.task.getGenerations({ taskId })
  return reply.items
}

export const listFrames = async (clients: ApiClients, sceneId: string) => {
  const reply = await clients.task.listFrames({ sceneId })
  return reply.frames
}

export const selectScene = (clients: ApiClients, taskId: string, sceneId: string) =>
  clients.task.selectScene({ taskId, sceneId })

export const rateSceneQuality = (
  clients: ApiClients,
  payload: Parameters<ApiClients["task"]["rateQuality"]>[0],
) => clients.task.rateQuality(payload)

export const generateStoryboard = async (
  clients: ApiClients,
  payload: {
    sceneId: string
    desiredShots?: number
    persistEntities?: boolean
    updatedBy?: string
    characters?: string[]
    locations?: string[]
    props?: string[]
    tone?: string
    visualStyle?: string
    timeOfDay?: string
  },
) => {
  const reply = await clients.task.generateStoryboard({
    sceneId: payload.sceneId,
    sceneText: "",
    sceneTitle: "",
    visualTone: [],
    keyMoments: [],
    desiredShots: payload.desiredShots ?? 0,
    characters: payload.characters ?? [],
    locations: payload.locations ?? [],
    props: payload.props ?? [],
    tone: payload.tone ?? "",
    visualStyle: payload.visualStyle ?? "",
    timeOfDay: payload.timeOfDay ?? "",
    updatedBy: payload.updatedBy ?? "",
    persistEntities: payload.persistEntities ?? false,
  })
  return reply
}

export const getSceneProcessingStatus = async (clients: ApiClients, sceneId: string) => {
  const reply = await clients.task.getSceneProcessingStatus({
    sceneId,
  })
  return reply
}

type ListFrameJobsFilter = {
  taskId: string
  sceneId: string
  generationId: string
  jobType?: FrameJobType
  status?: FrameJobStatus
  limit?: number
  offset?: number
}

export const listFrameJobs = async (
  clients: ApiClients,
  filter: ListFrameJobsFilter,
): Promise<FrameJob[]> => {
  const reply = await clients.task.listFrameJobs({
    taskId: filter.taskId,
    sceneId: filter.sceneId,
    generationId: filter.generationId,
    jobType: filter.jobType ?? FrameJobType.UNKNOWN,
    status: filter.status ?? FrameJobStatus.UNKNOWN,
    limit: filter.limit ?? 50,
    offset: filter.offset ?? 0,
  })
  return reply.jobs
}

export const editFrame = (
  clients: ApiClients,
  payload: Parameters<ApiClients["task"]["editFrame"]>[0],
) => clients.task.editFrame(payload)

export const animateFrame = (
  clients: ApiClients,
  payload: Parameters<ApiClients["task"]["animateFrame"]>[0],
) => clients.task.animateFrame(payload)

type BatchUpdateShotsInput = {
  updates: ShotEntitiesPatch[]
  updatedBy: string
}

export const batchUpdateShots = async (
  clients: ApiClients,
  input: BatchUpdateShotsInput,
): Promise<BatchUpdateShotsReply> =>
  clients.task.batchUpdateShots({
    updates: input.updates,
    updatedBy: input.updatedBy,
  })

type ShotScriptPayload = Omit<ShotScriptInput, "$typeName">

const normalizeShotScript = (script: ShotScriptPayload): ShotScriptPayload => ({
  description: script.description ?? "",
  camera: script.camera ?? "",
  action: script.action ?? "",
  notes: script.notes ?? "",
  characters: script.characters ?? [],
  locations: script.locations ?? [],
  props: script.props ?? [],
  tone: script.tone ?? "",
  visualStyle: script.visualStyle ?? "",
  timeOfDay: script.timeOfDay ?? "",
  shotDuration: script.shotDuration ?? 0,
})

export const createShot = async (
  clients: ApiClients,
  input: {
    sceneId: string
    afterShotId?: string | null
    persistEntities?: boolean
    author?: string
    script: ShotScriptPayload
  },
): Promise<Shot> =>
  clients.task.createShot({
    sceneId: input.sceneId,
    afterShotId: input.afterShotId ?? "",
    persistEntities: input.persistEntities ?? false,
    author: input.author ?? "",
    shot: normalizeShotScript(input.script),
  })

export const updateShotScript = async (
  clients: ApiClients,
  input: { shotId: string; author?: string; script: ShotScriptPayload },
): Promise<Shot> =>
  clients.task.updateShotScript({
    shotId: input.shotId,
    author: input.author ?? "",
    shot: normalizeShotScript(input.script),
  })

export const deleteShot = async (clients: ApiClients, shotId: string) =>
  clients.task.deleteShot({ shotId })

export const reorderFrames = async (clients: ApiClients, input: ReorderFramesRequest) => {
  const reply = await clients.task.reorderFrames(input)
  return reply.frames
}

export const listFrameComments = async (clients: ApiClients, frameId: string) => {
  const reply = await clients.task.listFrameComments({ frameId })
  return reply.comments
}

export const createFrameComment = async (
  clients: ApiClients,
  frameId: string,
  message: string,
  author?: string,
) =>
  clients.task.createFrameComment({
    frameId,
    message,
    author: author ?? "",
  })

export const deleteFrameComment = async (clients: ApiClients, commentId: string) => {
  await clients.task.deleteFrameComment({ commentId })
}

export const findGenerationById = async (clients: ApiClients, generationId: string) => {
  const taskIds = (await loadTaskIdsForLookup(clients)).filter(Boolean)
  for (const taskId of taskIds) {
    const reply = await clients.task.getGenerations({ taskId })
    const generation = reply.items.find((item) => item.id === generationId)
    if (generation) {
      return { generation, taskId }
    }
  }

  return null
}

export const findSceneById = async (clients: ApiClients, sceneId: string) => {
  const taskIds = await loadTaskIdsForLookup(clients)
  for (const taskId of taskIds) {
    const reply = await clients.task.listScenes({ taskId })
    const scene = reply.scenes.find((item) => item.id === sceneId)
    if (scene) {
      return { scene, taskId }
    }
  }

  return null
}

const loadTaskIdsForLookup = async (clients: ApiClients): Promise<string[]> => {
  const tasks = await listTasks(clients, { limit: 200 })
  return tasks.map((task) => task.id)
}

type ExportJobInput = {
  taskId: string
  sceneId?: string
  frameIds?: string[]
  format: number
  scope: number
  quality: number
}

type ExportJobListFilter = {
  taskId: string
  sceneId?: string
  format?: number
  scope?: number
  status?: number
  limit?: number
  offset?: number
}

export const createExportJob = async (clients: ApiClients, payload: ExportJobInput) =>
  clients.task.createExportJob({
    taskId: payload.taskId,
    sceneId: payload.sceneId,
    frameIds: payload.frameIds ?? [],
    format: payload.format,
    scope: payload.scope,
    quality: payload.quality,
  })

export const listExportJobs = async (clients: ApiClients, filters: ExportJobListFilter) => {
  const reply = await clients.task.listExportJobs({
    taskId: filters.taskId,
    sceneId: filters.sceneId,
    format: filters.format,
    scope: filters.scope,
    status: filters.status,
    limit: filters.limit,
    offset: filters.offset,
  })
  return reply.jobs
}

export const getExportJob = async (clients: ApiClients, exportJobId: string) =>
  clients.task.getExportJob({ exportJobId })

export const downloadExport = async (clients: ApiClients, exportJobId: string) =>
  clients.task.downloadExport({ exportJobId })

export const downloadFrame = async (clients: ApiClients, frameId: string) =>
  clients.task.downloadFrame({ frameId })

type ListJobsFilter = {
  limit?: number
  offset?: number
  taskId?: string
  jobType?: JobType
}

export const listJobs = async (
  clients: ApiClients,
  filters?: ListJobsFilter,
): Promise<ListJobsReply["jobs"]> => {
  const reply = await clients.task.listJobs({
    limit: filters?.limit ?? 20,
    offset: filters?.offset ?? 0,
    taskId: filters?.taskId ?? "",
    jobType: filters?.jobType ?? JobType.JOB_TYPE_UNKNOWN,
  })
  return reply.jobs
}

export const getJob = async (clients: ApiClients, jobId: string) => clients.task.getJob({ jobId })

export const listFrameJobEvents = async (
  clients: ApiClients,
  jobId: string,
): Promise<ListFrameJobEventsReply["events"]> => {
  const reply = await clients.task.listFrameJobEvents({ jobId })
  return reply.events
}

export const listSceneAudit = async (
  clients: ApiClients,
  sceneId: string,
  limit = 20,
  offset = 0,
): Promise<ListSceneAuditReply["events"]> => {
  const reply = await clients.task.listSceneAudit({ sceneId, limit, offset })
  return reply.events
}

export const listShotAudit = async (
  clients: ApiClients,
  shotId: string,
  limit = 20,
  offset = 0,
): Promise<ListShotAuditReply["events"]> => {
  const reply = await clients.task.listShotAudit({ shotId, limit, offset })
  return reply.events
}

export const listNotifications = async (
  clients: ApiClients,
  options?: { limit?: number; offset?: number; unreadOnly?: boolean },
): Promise<ListNotificationsReply> => {
  const reply = await clients.task.listNotifications({
    limit: options?.limit ?? 50,
    offset: options?.offset ?? 0,
    unreadOnly: options?.unreadOnly ?? false,
  })
  return reply
}

export const markNotificationRead = async (
  clients: ApiClients,
  notificationId: string,
): Promise<MarkNotificationReadReply> => {
  return clients.task.markNotificationRead({ notificationId })
}

export const markAllNotificationsRead = async (
  clients: ApiClients,
): Promise<MarkAllNotificationsReadReply> => {
  return clients.task.markAllNotificationsRead({})
}
