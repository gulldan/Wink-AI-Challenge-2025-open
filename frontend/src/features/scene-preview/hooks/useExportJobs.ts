import { useMemo } from "react"
import { useQuery } from "@tanstack/react-query"
import { listExportJobs, toUiExportJob } from "@/api"
import type { UiExportJob } from "@/api/transformers"
import type { ApiClients } from "@/contexts/ApiProvider"

export interface UseExportJobsOptions {
  clients: ApiClients | null
  taskId: string
  sceneId: string
}

export const useExportJobs = ({ clients, taskId, sceneId }: UseExportJobsOptions) => {
  const exportJobsQuery = useQuery({
    queryKey: ["exportJobs", taskId, sceneId],
    queryFn: async () => {
      if (!clients || !taskId) return []
      return listExportJobs(clients, { taskId, sceneId })
    },
    enabled: Boolean(clients && taskId && sceneId),
    refetchInterval: 15_000,
  })

  const exportJobs = useMemo<UiExportJob[]>(() => {
    const jobs = exportJobsQuery.data ?? []
    return jobs
      .map((job) => toUiExportJob(job))
      .sort((a, b) => {
        const left = Date.parse(b.createdAt ?? "") || 0
        const right = Date.parse(a.createdAt ?? "") || 0
        return left - right
      })
  }, [exportJobsQuery.data])

  return {
    exportJobsQuery,
    exportJobs,
  }
}
