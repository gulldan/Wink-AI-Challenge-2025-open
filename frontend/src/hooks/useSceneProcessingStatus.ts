import { useQuery } from "@tanstack/react-query"
import { useApi } from "@/contexts/ApiProvider"
import { getSceneProcessingStatus } from "@/api"

export const useSceneProcessingStatus = (sceneId: string | null) => {
  const { clients } = useApi()

  return useQuery({
    queryKey: ["sceneProcessingStatus", sceneId],
    queryFn: async () => {
      if (!clients || !sceneId) return null
      return getSceneProcessingStatus(clients, sceneId)
    },
    enabled: Boolean(clients && sceneId),
    // Always fetch on mount to get current status from backend
    staleTime: 0,
    refetchInterval: (data) => {
      // Poll every 2-3 seconds if processing is active
      if (data?.isStoryboardGenerating || data?.isImageGenerating) {
        return 2500
      }
      return false
    },
  })
}
