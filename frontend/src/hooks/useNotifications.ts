import { useQuery, useMutation, useQueryClient } from "@tanstack/react-query"
import { useApi } from "@/contexts/ApiProvider"
import { listNotifications, markNotificationRead, markAllNotificationsRead } from "@/api"

export interface UseNotificationsOptions {
  limit?: number
  unreadOnly?: boolean
  refetchInterval?: number | false
}

export const useDbNotifications = (options: UseNotificationsOptions = {}) => {
  const { clients } = useApi()
  const queryClient = useQueryClient()
  const { limit = 50, unreadOnly = false, refetchInterval = false } = options

  const notificationsQuery = useQuery({
    queryKey: ["notifications", { unreadOnly, limit }],
    queryFn: async () => {
      if (!clients) throw new Error("API client is not ready")
      try {
        const reply = await listNotifications(clients, { limit, offset: 0, unreadOnly })
        console.log(
          "[useDbNotifications] Fetched notifications:",
          reply.notifications.length,
          "unread:",
          reply.unreadCount,
        )
        return {
          notifications: reply.notifications,
          unreadCount: reply.unreadCount,
        }
      } catch (error) {
        console.error("[useDbNotifications] Error fetching notifications:", error)
        throw error
      }
    },
    enabled: Boolean(clients),
    refetchInterval: refetchInterval || false, // Only poll when explicitly requested or when dropdown is open
    staleTime: 2000, // Consider data stale after 2 seconds
    refetchOnMount: true, // Always fetch on mount
    refetchOnWindowFocus: true, // Refetch when window gains focus
    refetchIntervalInBackground: true, // Continue polling even when tab is in background
  })

  const markReadMutation = useMutation({
    mutationFn: async (notificationId: string) => {
      if (!clients) throw new Error("API client is not ready")
      return markNotificationRead(clients, notificationId)
    },
    onSuccess: () => {
      queryClient.invalidateQueries({ queryKey: ["notifications"] })
    },
  })

  const markAllReadMutation = useMutation({
    mutationFn: async () => {
      if (!clients) throw new Error("API client is not ready")
      return markAllNotificationsRead(clients)
    },
    onSuccess: () => {
      queryClient.invalidateQueries({ queryKey: ["notifications"] })
    },
  })

  return {
    notifications: notificationsQuery.data?.notifications ?? [],
    unreadCount: notificationsQuery.data?.unreadCount ?? 0,
    isLoading: notificationsQuery.isLoading,
    error: notificationsQuery.error,
    refetch: notificationsQuery.refetch,
    markAsRead: markReadMutation.mutate,
    markAllAsRead: markAllReadMutation.mutate,
    isMarkingRead: markReadMutation.isPending,
    isMarkingAllRead: markAllReadMutation.isPending,
  }
}
