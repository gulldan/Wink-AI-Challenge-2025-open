import { useQuery } from "@tanstack/react-query"
import { useApi } from "@/contexts/ApiProvider"
import { findSceneById, toUiScene } from "@/api"
import { useMemo } from "react"

export const useScene = (sceneId: string | undefined) => {
  const { clients } = useApi()

  const query = useQuery({
    queryKey: ["storyboard-scene", sceneId],
    queryFn: async () => {
      if (!clients || !sceneId) return null
      return findSceneById(clients, sceneId)
    },
    enabled: Boolean(clients && sceneId),
  })

  const taskId = query.data?.taskId ?? ""
  const scene = useMemo(() => {
    if (!query.data?.scene) return null
    return toUiScene(query.data.scene)
  }, [query.data?.scene])

  return { query, scene, taskId }
}
