import { createClient, type Client } from "@connectrpc/connect"
import { createGrpcWebTransport } from "@connectrpc/connect-web"
import { UploadService, TaskService } from "@/api/generated/registry"
import type { HealthRequest } from "@/api/generated/types"
export type UploadServiceClient = Client<typeof UploadService>
export type TaskServiceClient = Client<typeof TaskService>

export type ApiClients = {
  upload: UploadServiceClient
  task: TaskServiceClient
}

export const createGrpcClients = (baseUrl?: string): ApiClients => {
  let resolvedBaseUrl = baseUrl ?? import.meta.env.VITE_API_BASE_URL

  if (!resolvedBaseUrl) {
    throw new Error("VITE_API_BASE_URL is not configured")
  }

  if (resolvedBaseUrl.startsWith("/")) {
    resolvedBaseUrl = `${window.location.origin}${resolvedBaseUrl}`
  }

  const transport = createGrpcWebTransport({ baseUrl: resolvedBaseUrl })

  return {
    upload: createClient(UploadService, transport),
    task: createClient(TaskService, transport),
  }
}

export const healthRequest: HealthRequest = {}
