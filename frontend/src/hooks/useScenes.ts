import { useQuery } from "@tanstack/react-query"
import { useApi } from "@/contexts/ApiProvider"
import { loadScenes, toUiScene } from "@/api"
import { useMemo } from "react"

export const useScenes = (taskId: string | undefined) => {
  const { clients } = useApi()

  const query = useQuery({
    queryKey: ["scenes", taskId],
    queryFn: () => {
      if (!clients) throw new Error("API client is not ready")
      return loadScenes(clients, taskId ?? "")
    },
    enabled: Boolean(clients && taskId),
  })

  const scenes = useMemo(() => (query.data ?? []).map((scene) => toUiScene(scene)), [query.data])

  return { query, scenes }
}
