import { useMemo } from "react"
import { useQuery } from "@tanstack/react-query"
import { listSceneAudit, listShotAudit } from "@/api"
import { describeAuditEvent } from "../utils/helpers"
import type { ApiClients } from "@/contexts/ApiProvider"

export interface UseAuditHistoryOptions {
  clients: ApiClients | null
  sceneId: string
  shotId: string
  t: (key: string) => string
}

export const useAuditHistory = ({ clients, sceneId, shotId, t }: UseAuditHistoryOptions) => {
  const sceneAuditQuery = useQuery({
    queryKey: ["sceneAudit", sceneId],
    queryFn: async () => {
      if (!clients || !sceneId) return []
      return listSceneAudit(clients, sceneId)
    },
    enabled: Boolean(clients && sceneId),
    staleTime: 60_000,
  })

  const shotAuditQuery = useQuery({
    queryKey: ["shotAudit", shotId],
    queryFn: async () => {
      if (!clients || !shotId) return []
      return listShotAudit(clients, shotId)
    },
    enabled: Boolean(clients && shotId),
    staleTime: 60_000,
  })

  const sceneAuditEvents = useMemo(
    () =>
      (sceneAuditQuery.data ?? []).map((event) => ({
        id: event.id,
        updatedBy: event.updatedBy || t("auditUnknownUser"),
        createdAt: event.updatedAt,
        version: event.entitiesVersion,
        summary: describeAuditEvent(event, t),
      })),
    [sceneAuditQuery.data, t],
  )

  const shotAuditEvents = useMemo(
    () =>
      (shotAuditQuery.data ?? []).map((event) => ({
        id: event.id,
        updatedBy: event.updatedBy || t("auditUnknownUser"),
        createdAt: event.updatedAt,
        version: event.entitiesVersion,
        summary: describeAuditEvent(
          {
            characters: event.characters,
            locations: event.locations,
            props: event.props,
            tone: event.tone,
            visualStyle: event.visualStyle,
            timeOfDay: event.timeOfDay,
            shotDuration: event.shotDuration,
          },
          t,
        ),
      })),
    [shotAuditQuery.data, t],
  )

  return {
    sceneAuditQuery,
    shotAuditQuery,
    sceneAuditEvents,
    shotAuditEvents,
  }
}
