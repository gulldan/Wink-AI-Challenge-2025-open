import { useQuery } from "@tanstack/react-query"
import { useApi } from "@/contexts/ApiProvider"
import { loadTask, toUiTask } from "@/api"
import { useMemo } from "react"

export const useTask = (taskId: string | undefined) => {
  const { clients } = useApi()

  const query = useQuery({
    queryKey: ["task", taskId],
    queryFn: () => {
      if (!clients) throw new Error("API client is not ready")
      return loadTask(clients, taskId ?? "")
    },
    enabled: Boolean(clients && taskId),
  })

  const task = useMemo(() => (query.data ? toUiTask(query.data) : null), [query.data])

  return { query, task }
}
