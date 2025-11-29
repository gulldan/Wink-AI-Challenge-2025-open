import { useMemo } from "react"
import { useQuery } from "@tanstack/react-query"
import { findSceneById, toUiScene } from "@/api"
import type { UiShot } from "@/api/transformers"
import type { ApiClients } from "@/contexts/ApiProvider"

export interface UseSceneDataOptions {
  clients: ApiClients | null
  sceneId: string
}

export const useSceneData = ({ clients, sceneId }: UseSceneDataOptions) => {
  const sceneQuery = useQuery({
    queryKey: ["scene", sceneId],
    queryFn: async () => {
      if (!clients || !sceneId) return null
      return findSceneById(clients, sceneId)
    },
    enabled: Boolean(clients && sceneId),
  })

  const taskId = sceneQuery.data?.taskId ?? ""

  const normalizedScene = useMemo(() => {
    if (!sceneQuery.data?.scene) return undefined
    return toUiScene(sceneQuery.data.scene)
  }, [sceneQuery.data?.scene])

  const orderedShots = useMemo<UiShot[]>(() => {
    const baseShots = normalizedScene?.shots ?? []
    return [...baseShots].sort((left, right) => left.index - right.index)
  }, [normalizedScene?.shots])

  return {
    sceneQuery,
    taskId,
    scene: normalizedScene,
    shots: orderedShots,
  }
}
