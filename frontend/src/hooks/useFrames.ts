import { useQuery } from "@tanstack/react-query"
import { useApi } from "@/contexts/ApiProvider"
import { listFrames, toUiFrame } from "@/api"
import { useMemo } from "react"

export const useFrames = (sceneId: string | undefined) => {
  const { clients } = useApi()

  const query = useQuery({
    queryKey: ["storyboard-frames", sceneId],
    queryFn: async () => {
      if (!clients || !sceneId) return []
      return listFrames(clients, sceneId)
    },
    enabled: Boolean(clients && sceneId),
  })

  const frames = useMemo(() => (query.data ?? []).map((frame) => toUiFrame(frame)), [query.data])

  return { query, frames }
}
