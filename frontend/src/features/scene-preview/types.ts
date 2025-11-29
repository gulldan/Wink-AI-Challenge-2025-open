export interface QualityOption {
  id: string
  label: string
  description: string
  eta: string
}

export interface StyleOptions {
  sketch: QualityOption
  standard: QualityOption
  premium: QualityOption
}

export interface AuditEvent {
  id: string
  updatedBy: string
  createdAt: string
  version?: number
  summary: string
}

export type AuditTab = "shot" | "scene"
