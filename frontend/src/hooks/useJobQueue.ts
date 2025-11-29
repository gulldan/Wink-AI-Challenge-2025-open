import { useQuery } from "@tanstack/react-query"
import { useApi } from "@/contexts/ApiProvider"
import { listJobs } from "@/api"
import { JobStatus } from "@/api/generated/proto/wink/v1/task_pb"

export interface UseJobQueueOptions {
  limit?: number
  refetchInterval?: number | false
}

export const useJobQueue = (options: UseJobQueueOptions = {}) => {
  const { clients } = useApi()
  const { limit = 20, refetchInterval = false } = options

  const jobsQuery = useQuery({
    queryKey: ["jobQueue"],
    queryFn: async () => {
      if (!clients) throw new Error("API client is not ready")
      const allJobs = await listJobs(clients, { limit })
      // Filter for pending and running jobs
      const activeJobs = allJobs.filter(
        (job) =>
          job.status === JobStatus.JOB_STATUS_PENDING ||
          job.status === JobStatus.JOB_STATUS_RUNNING,
      )
      return activeJobs
    },
    enabled: Boolean(clients),
    refetchInterval: refetchInterval || 3000, // Poll every 3 seconds by default
    staleTime: 1000, // Consider data stale after 1 second
    refetchOnMount: true, // Always fetch on mount
    refetchOnWindowFocus: true, // Refetch when window gains focus
    refetchIntervalInBackground: true, // Continue polling even when tab is in background
  })

  const activeJobs = jobsQuery.data ?? []
  const queueSize = activeJobs.length

  return {
    jobs: activeJobs,
    queueSize,
    isLoading: jobsQuery.isLoading,
    error: jobsQuery.error,
    refetch: jobsQuery.refetch,
  }
}
