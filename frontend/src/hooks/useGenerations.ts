import { useQuery } from "@tanstack/react-query"
import { useApi } from "@/contexts/ApiProvider"
import { loadGenerations } from "@/api"

export const useGenerations = (taskId: string | undefined) => {
  const { clients } = useApi()

  const query = useQuery({
    queryKey: ["generations", taskId],
    queryFn: () => {
      if (!clients) throw new Error("API client is not ready")
      return loadGenerations(clients, taskId ?? "")
    },
    enabled: Boolean(clients && taskId),
    staleTime: 30_000,
  })

  return { query, generations: query.data ?? [] }
}
