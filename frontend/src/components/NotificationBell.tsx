import { useState, useEffect, useMemo } from "react"
import { Bell, CheckCircle2, XCircle, Info, Clock, Loader2, X, AlertTriangle } from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"
import { useDbNotifications } from "@/hooks/useNotifications"
import { useJobQueue } from "@/hooks/useJobQueue"
import { useNotifications } from "@/contexts/NotificationCenter"
import { Popover, PopoverContent, PopoverTrigger } from "@/components/ui/popover"
import { Button } from "@/components/ui/button"
import { JobStatus } from "@/api/generated/proto/wink/v1/task_pb"
import { formatDistanceToNow } from "date-fns"
import { ru, enUS } from "date-fns/locale"

const formatRelativeTime = (dateString: string, locale: "ru" | "en"): string => {
  try {
    const date = new Date(dateString)
    const localeObj = locale === "ru" ? ru : enUS
    return formatDistanceToNow(date, { addSuffix: true, locale: localeObj })
  } catch {
    return ""
  }
}

const getNotificationIcon = (type: string, kind?: string) => {
  // Handle NotificationCenter notification kinds
  if (kind === "error") {
    return <XCircle className="h-4 w-4 text-red-600" />
  }
  if (kind === "warning") {
    return <AlertTriangle className="h-4 w-4 text-amber-600" />
  }
  if (kind === "success") {
    return <CheckCircle2 className="h-4 w-4 text-emerald-600" />
  }
  if (kind === "info") {
    return <Info className="h-4 w-4 text-blue-600" />
  }
  // Handle database notification types
  switch (type) {
    case "job_completed":
      return <CheckCircle2 className="h-4 w-4 text-emerald-600" />
    case "job_failed":
      return <XCircle className="h-4 w-4 text-red-600" />
    case "job_progress":
      return <Loader2 className="h-4 w-4 animate-spin text-blue-600" />
    default:
      return <Info className="h-4 w-4 text-blue-600" />
  }
}

const getJobStatusIcon = (status: JobStatus) => {
  switch (status) {
    case JobStatus.JOB_STATUS_RUNNING:
      return <Loader2 className="h-3 w-3 animate-spin text-blue-600" />
    case JobStatus.JOB_STATUS_PENDING:
      return <Clock className="h-3 w-3 text-amber-600" />
    default:
      return null
  }
}

export const NotificationBell = () => {
  const { t, language } = useLanguage()
  const [isOpen, setIsOpen] = useState(false)
  const { notifications: inMemoryNotifications } = useNotifications()

  // First, get jobs to check if there are active tasks
  const {
    jobs,
    queueSize,
    isLoading: queueLoading,
    refetch: refetchJobs,
  } = useJobQueue({
    limit: 10,
    refetchInterval: isOpen ? 1500 : 2000, // Poll every 2s when closed, 1.5s when open
  })

  // Then, get notifications with dynamic interval based on active jobs
  const {
    notifications,
    unreadCount,
    isLoading: notificationsLoading,
    markAsRead,
    markAllAsRead,
    isMarkingAllRead,
    error: notificationsError,
    refetch: refetchNotifications,
  } = useDbNotifications({
    limit: 10,
    unreadOnly: false,
    // Poll more frequently when there are active jobs or when dropdown is open
    refetchInterval: queueSize > 0 ? 2000 : isOpen ? 3000 : 5000, // Every 2s if jobs active, 3s if open, 5s if closed
  })

  // Force immediate refetch when dropdown opens
  useEffect(() => {
    if (isOpen) {
      void refetchNotifications()
      void refetchJobs()
    }
  }, [isOpen, refetchNotifications, refetchJobs])

  // More aggressive polling when dropdown is open and there are active jobs
  useEffect(() => {
    if (isOpen && queueSize > 0) {
      const interval = setInterval(() => {
        void refetchNotifications()
        void refetchJobs()
      }, 1500) // Every 1.5 seconds when open and jobs are active
      return () => clearInterval(interval)
    }
  }, [isOpen, queueSize, refetchNotifications, refetchJobs])

  // Combine database notifications with in-memory notifications from NotificationCenter
  const allNotifications = useMemo(() => {
    // Convert in-memory notifications to a compatible format
    const inMemoryFormatted = inMemoryNotifications.map((n) => ({
      id: n.id,
      type: n.kind === "error" ? "error" : n.kind === "warning" ? "warning" : "info",
      title: n.title,
      message: n.description,
      createdAt: new Date(n.createdAt).toISOString(),
      read: false, // In-memory notifications are always unread
      kind: n.kind, // Preserve kind for icon rendering
    }))
    // Combine and sort by creation time (newest first)
    const combined = [...notifications, ...inMemoryFormatted]
    return combined.sort((a, b) => {
      const timeA = new Date(a.createdAt || 0).getTime()
      const timeB = new Date(b.createdAt || 0).getTime()
      return timeB - timeA
    })
  }, [notifications, inMemoryNotifications])

  const unreadNotifications = allNotifications.filter((n) => !n.read)
  const displayCount = Math.max(unreadCount, inMemoryNotifications.length) || queueSize

  // Debug: log when notifications change
  useEffect(() => {
    if (notifications.length > 0 || unreadCount > 0 || queueSize > 0) {
      console.log("[NotificationBell] State:", {
        notifications: notifications.length,
        unreadCount,
        queueSize,
        displayCount,
        isLoading: notificationsLoading,
        error: notificationsError,
      })
    }
  }, [
    notifications.length,
    unreadCount,
    queueSize,
    displayCount,
    notificationsLoading,
    notificationsError,
  ])

  return (
    <Popover open={isOpen} onOpenChange={setIsOpen}>
      <PopoverTrigger asChild>
        <button
          type="button"
          className="relative inline-flex items-center justify-center rounded-xl border border-border/40 bg-white/50 p-2 text-sm font-medium backdrop-blur-xl transition-all hover:border-border/60 hover:bg-white/70"
          aria-label={t("notificationsToggle")}
        >
          <Bell className="h-5 w-5 text-foreground" strokeWidth={2} />
          {displayCount > 0 && (
            <span className="absolute -right-1 -top-1 flex h-5 w-5 items-center justify-center rounded-full bg-red-500 text-xs font-semibold text-white shadow-sm transition-all">
              {displayCount > 99 ? "99+" : displayCount}
            </span>
          )}
        </button>
      </PopoverTrigger>
      <PopoverContent className="w-[400px] p-0" align="end" sideOffset={8}>
        <div className="flex max-h-[600px] flex-col">
          {/* Header */}
          <div className="flex items-center justify-between border-b border-border/60 px-4 py-3">
            <h3 className="text-sm font-semibold text-foreground">{t("notificationsTitle")}</h3>
            {(unreadNotifications.length > 0 || inMemoryNotifications.length > 0) && (
              <Button
                type="button"
                variant="ghost"
                size="sm"
                onClick={() => markAllAsRead()}
                disabled={isMarkingAllRead}
                className="h-7 text-xs"
              >
                {isMarkingAllRead ? t("marking") : t("markAllRead")}
              </Button>
            )}
          </div>

          {/* Content */}
          <div className="overflow-y-auto">
            {/* Notifications Section */}
            <div className="border-b border-border/60 p-2">
              <div className="mb-2 px-2 text-xs font-semibold uppercase tracking-wider text-muted-foreground">
                {t("notifications")}
              </div>
              {notificationsLoading ? (
                <div className="flex items-center justify-center py-8">
                  <Loader2 className="h-5 w-5 animate-spin text-muted-foreground" />
                </div>
              ) : notificationsError ? (
                <div className="flex flex-col items-center justify-center py-8 text-center">
                  <XCircle className="h-8 w-8 text-red-500/50 mb-2" />
                  <p className="text-sm text-muted-foreground">
                    {t("notificationsError") || "Ошибка загрузки уведомлений"}
                  </p>
                  <p className="text-xs text-muted-foreground/70 mt-1">
                    {notificationsError instanceof Error
                      ? notificationsError.message
                      : String(notificationsError)}
                  </p>
                </div>
              ) : allNotifications.length === 0 ? (
                <div className="flex flex-col items-center justify-center py-8 text-center">
                  <Bell className="h-8 w-8 text-muted-foreground/50 mb-2" />
                  <p className="text-sm text-muted-foreground">{t("notificationsEmpty")}</p>
                </div>
              ) : (
                <div className="space-y-1">
                  {allNotifications.map((notification) => {
                    // Check if this is an in-memory notification (has kind property)
                    const isInMemory = "kind" in notification && notification.kind !== undefined
                    return (
                      <div
                        key={notification.id}
                        className={`group flex items-start gap-3 rounded-lg border px-3 py-2 text-sm transition-colors ${
                          notification.read
                            ? "border-border/40 bg-white"
                            : "border-primary/30 bg-primary/5"
                        }`}
                      >
                        <div className="mt-0.5 flex-shrink-0">
                          {getNotificationIcon(notification.type, notification.kind)}
                        </div>
                        <div className="flex-1 min-w-0">
                          <p
                            className={`text-xs font-medium ${
                              notification.read ? "text-muted-foreground" : "text-foreground"
                            }`}
                          >
                            {notification.title}
                          </p>
                          {notification.message && (
                            <p className="mt-0.5 text-xs text-muted-foreground line-clamp-2">
                              {notification.message}
                            </p>
                          )}
                          {notification.createdAt && (
                            <p className="mt-1 text-[10px] text-muted-foreground/70">
                              {formatRelativeTime(notification.createdAt, language)}
                            </p>
                          )}
                        </div>
                        {!notification.read && !isInMemory && (
                          <button
                            type="button"
                            onClick={() => markAsRead(notification.id)}
                            className="ml-2 flex-shrink-0 opacity-0 transition-opacity group-hover:opacity-100"
                            aria-label={t("markAsRead")}
                          >
                            <X className="h-3 w-3 text-muted-foreground hover:text-foreground" />
                          </button>
                        )}
                      </div>
                    )
                  })}
                </div>
              )}
            </div>

            {/* Queue Section */}
            {queueSize > 0 && (
              <div className="p-2">
                <div className="mb-2 px-2 text-xs font-semibold uppercase tracking-wider text-muted-foreground">
                  {t("queueTitle")} ({queueSize})
                </div>
                {queueLoading ? (
                  <div className="flex items-center justify-center py-4">
                    <Loader2 className="h-4 w-4 animate-spin text-muted-foreground" />
                  </div>
                ) : (
                  <div className="space-y-1">
                    {jobs.slice(0, 7).map((job) => (
                      <div
                        key={job.id}
                        className="flex items-center gap-2 rounded-lg border border-border/40 bg-white px-3 py-2 text-xs"
                      >
                        <div className="flex-shrink-0">{getJobStatusIcon(job.status)}</div>
                        <div className="flex-1 min-w-0">
                          <p className="font-medium text-foreground">
                            {job.jobType === 2
                              ? t("jobTypeStoryboardLabel")
                              : job.jobType === 3
                                ? t("jobTypeImageSketchLabel")
                                : job.jobType === 4
                                  ? t("jobTypeImageColorLabel")
                                  : job.jobType === 5
                                    ? t("jobTypeImageFinalLabel")
                                    : t("jobTypeUnknownLabel")}
                          </p>
                          {job.progress > 0 && (
                            <div className="mt-1 h-1 w-full overflow-hidden rounded-full bg-muted">
                              <div
                                className="h-full bg-primary transition-all"
                                style={{ width: `${job.progress}%` }}
                              />
                            </div>
                          )}
                        </div>
                      </div>
                    ))}
                    {jobs.length > 7 && (
                      <p className="px-2 py-1 text-xs text-muted-foreground">
                        {t("queueMore").replace("{{count}}", String(jobs.length - 7))}
                      </p>
                    )}
                  </div>
                )}
              </div>
            )}
          </div>
        </div>
      </PopoverContent>
    </Popover>
  )
}
