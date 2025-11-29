import type { DescEnum, DescMessage } from "@bufbuild/protobuf"
import type { EnumShape, MessageShape } from "@bufbuild/protobuf"
import { winkRegistry } from "./registry"

const requireMessage = (typeName: string): DescMessage => {
  const descriptor = winkRegistry.getMessage(typeName)
  if (!descriptor) {
    throw new Error(`Message descriptor not found for ${typeName}`)
  }
  return descriptor
}

const requireEnum = (typeName: string): DescEnum => {
  const descriptor = winkRegistry.getEnum(typeName)
  if (!descriptor) {
    throw new Error(`Enum descriptor not found for ${typeName}`)
  }
  return descriptor
}

export const HealthRequestSchema = requireMessage("wink.v1.HealthRequest")
export type HealthRequest = MessageShape<typeof HealthRequestSchema>

export const HealthReplySchema = requireMessage("wink.v1.HealthReply")
export type HealthReply = MessageShape<typeof HealthReplySchema>

export const StartUploadRequestSchema = requireMessage("wink.v1.StartUploadRequest")
export type StartUploadRequest = MessageShape<typeof StartUploadRequestSchema>

export const StartUploadReplySchema = requireMessage("wink.v1.StartUploadReply")
export type StartUploadReply = MessageShape<typeof StartUploadReplySchema>

export const UploadChunkRequestSchema = requireMessage("wink.v1.UploadChunkRequest")
export type UploadChunkRequest = MessageShape<typeof UploadChunkRequestSchema>

export const UploadChunkReplySchema = requireMessage("wink.v1.UploadChunkReply")
export type UploadChunkReply = MessageShape<typeof UploadChunkReplySchema>

export const FinishUploadRequestSchema = requireMessage("wink.v1.FinishUploadRequest")
export type FinishUploadRequest = MessageShape<typeof FinishUploadRequestSchema>

export const UploadResultSchema = requireMessage("wink.v1.UploadResult")
export type UploadResult = MessageShape<typeof UploadResultSchema>

export const AbortUploadRequestSchema = requireMessage("wink.v1.AbortUploadRequest")
export type AbortUploadRequest = MessageShape<typeof AbortUploadRequestSchema>

export const AbortUploadReplySchema = requireMessage("wink.v1.AbortUploadReply")
export type AbortUploadReply = MessageShape<typeof AbortUploadReplySchema>

export const TaskSchema = requireMessage("wink.v1.Task")
export type Task = MessageShape<typeof TaskSchema>

export const ShotSchema = requireMessage("wink.v1.Shot")
export type Shot = MessageShape<typeof ShotSchema>

export const SceneSchema = requireMessage("wink.v1.Scene")
export type Scene = MessageShape<typeof SceneSchema>

export const GenerationSchema = requireMessage("wink.v1.Generation")
export type Generation = MessageShape<typeof GenerationSchema>

export const ParseRequestSchema = requireMessage("wink.v1.ParseRequest")
export type ParseRequest = MessageShape<typeof ParseRequestSchema>

export const ParseReplySchema = requireMessage("wink.v1.ParseReply")
export type ParseReply = MessageShape<typeof ParseReplySchema>

export const GetTaskRequestSchema = requireMessage("wink.v1.GetTaskRequest")
export type GetTaskRequest = MessageShape<typeof GetTaskRequestSchema>

export const ListTasksRequestSchema = requireMessage("wink.v1.ListTasksRequest")
export type ListTasksRequest = MessageShape<typeof ListTasksRequestSchema>

export const ListTasksReplySchema = requireMessage("wink.v1.ListTasksReply")
export type ListTasksReply = MessageShape<typeof ListTasksReplySchema>

export const ListScenesRequestSchema = requireMessage("wink.v1.ListScenesRequest")
export type ListScenesRequest = MessageShape<typeof ListScenesRequestSchema>

export const ListScenesReplySchema = requireMessage("wink.v1.ListScenesReply")
export type ListScenesReply = MessageShape<typeof ListScenesReplySchema>

export const SelectSceneRequestSchema = requireMessage("wink.v1.SelectSceneRequest")
export type SelectSceneRequest = MessageShape<typeof SelectSceneRequestSchema>

export const RateQualityRequestSchema = requireMessage("wink.v1.RateQualityRequest")
export type RateQualityRequest = MessageShape<typeof RateQualityRequestSchema>

export const RequestGenerationRequestSchema = requireMessage("wink.v1.RequestGenerationRequest")
export type RequestGenerationRequest = MessageShape<typeof RequestGenerationRequestSchema>

export const GetGenerationsRequestSchema = requireMessage("wink.v1.GetGenerationsRequest")
export type GetGenerationsRequest = MessageShape<typeof GetGenerationsRequestSchema>

export const GetGenerationsReplySchema = requireMessage("wink.v1.GetGenerationsReply")
export type GetGenerationsReply = MessageShape<typeof GetGenerationsReplySchema>

export const ExportTaskRequestSchema = requireMessage("wink.v1.ExportTaskRequest")
export type ExportTaskRequest = MessageShape<typeof ExportTaskRequestSchema>

export const ExportTaskReplySchema = requireMessage("wink.v1.ExportTaskReply")
export type ExportTaskReply = MessageShape<typeof ExportTaskReplySchema>

export const StatusEnum = requireEnum("wink.v1.Status")
export type Status = EnumShape<typeof StatusEnum>

export const QualityLevelEnum = requireEnum("wink.v1.QualityLevel")
export type QualityLevel = EnumShape<typeof QualityLevelEnum>
