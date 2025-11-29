import {
  createContext,
  useCallback,
  useContext,
  useEffect,
  useMemo,
  useRef,
  useState,
  type ReactNode,
} from "react"
import { useApi } from "@/contexts/ApiProvider"
import { useLanguage } from "@/contexts/LanguageContext"

type NotificationKind = "info" | "success" | "warning" | "error"

type NotificationAction = {
  label: string
  handler: () => void
  variant?: "solid" | "ghost"
}

type Notification = {
  id: string
  code?: string
  kind: NotificationKind
  title: string
  description?: string
  actions?: NotificationAction[]
  persistent?: boolean
  autoDismissMs?: number
  createdAt: number
}

type NotificationInput = Omit<Notification, "id" | "createdAt">

interface NotificationContextValue {
  notifications: Notification[]
  pushNotification: (notification: NotificationInput & { id?: string }) => string
  dismissNotification: (id: string) => void
  notifyUploadError: (args: { filename: string; retry?: () => void }) => void
  notifyJobFailure: (args: {
    jobLabel: string
    onRetry?: () => void
    onDowngrade?: () => void
  }) => void
  notifyLimit: (args: { limitLabel: string; suggestion?: string }) => void
}

const NotificationContext = createContext<NotificationContextValue | null>(null)

// Toasts are disabled - notifications are shown in NotificationBell

export const NotificationProvider = ({ children }: { children: ReactNode }) => {
  const { status, refresh } = useApi()
  const { t } = useLanguage()
  const [notifications, setNotifications] = useState<Notification[]>([])
  const timersRef = useRef<Record<string, number>>({})
  const previousStatus = useRef(status)
  const offlineNotificationId = useRef<string | null>(null)

  const dismissNotification = useCallback((id: string) => {
    setNotifications((prev) => prev.filter((item) => item.id !== id))
    const timerId = timersRef.current[id]
    if (timerId) {
      window.clearTimeout(timerId)
      delete timersRef.current[id]
    }
  }, [])

  const scheduleAutoDismiss = useCallback(
    (notification: Notification) => {
      if (notification.persistent) return
      const duration = notification.autoDismissMs ?? 8_000
      if (timersRef.current[notification.id]) {
        window.clearTimeout(timersRef.current[notification.id])
      }
      timersRef.current[notification.id] = window.setTimeout(() => {
        dismissNotification(notification.id)
      }, duration)
    },
    [dismissNotification],
  )

  const pushNotification = useCallback(
    (input: NotificationInput & { id?: string }) => {
      const id = input.id ?? crypto.randomUUID()
      const notification: Notification = {
        ...input,
        id,
        createdAt: Date.now(),
      }
      setNotifications((prev) => {
        if (notification.code) {
          const exists = prev.find((item) => item.code === notification.code)
          if (exists) {
            return prev.map((item) => (item.code === notification.code ? notification : item))
          }
        }
        return [notification, ...prev].slice(0, 4)
      })
      scheduleAutoDismiss(notification)
      // Toasts are disabled - notifications are shown in NotificationBell
      return id
    },
    [scheduleAutoDismiss],
  )

  const notifyUploadError = useCallback(
    ({ filename, retry }: { filename: string; retry?: () => void }) => {
      pushNotification({
        code: `upload:${filename}`,
        kind: "error",
        title: t("notifyUploadFailedTitle"),
        description: t("notifyUploadFailedDescription"),
        actions: retry
          ? [
              {
                label: t("retryUpload"),
                handler: retry,
                variant: "solid",
              },
            ]
          : undefined,
        persistent: true,
      })
    },
    [pushNotification, t],
  )

  const notifyJobFailure = useCallback(
    ({
      jobLabel,
      onRetry,
      onDowngrade,
    }: {
      jobLabel: string
      onRetry?: () => void
      onDowngrade?: () => void
    }) => {
      pushNotification({
        code: `job:${jobLabel}`,
        kind: "warning",
        title: `${t("notifyJobFailedTitle")} · ${jobLabel}`,
        description: t("notifyJobFailedDescription"),
        actions: [
          ...(onRetry
            ? [
                {
                  label: t("notifyRetry"),
                  handler: onRetry,
                  variant: "solid",
                } as NotificationAction,
              ]
            : []),
          ...(onDowngrade
            ? [
                {
                  label: t("notifyLowerQuality"),
                  handler: onDowngrade,
                  variant: "ghost",
                } as NotificationAction,
              ]
            : []),
        ],
        persistent: Boolean(onRetry || onDowngrade),
        autoDismissMs: onRetry || onDowngrade ? 15_000 : 8_000,
      })
    },
    [pushNotification, t],
  )

  const notifyLimit = useCallback(
    ({ limitLabel, suggestion }: { limitLabel: string; suggestion?: string }) => {
      pushNotification({
        kind: "info",
        title: `${t("notifyLimitTitle")} · ${limitLabel}`,
        description: suggestion ?? t("notifyLimitDescription"),
        autoDismissMs: 10_000,
      })
    },
    [pushNotification, t],
  )

  const ensureStatusNotification = useCallback(() => {
    if (status === "offline" && previousStatus.current !== "offline") {
      offlineNotificationId.current = pushNotification({
        code: "api-offline",
        kind: "warning",
        title: t("notifyBackendOfflineTitle"),
        description: t("notifyBackendOfflineDescription"),
        actions: [
          {
            label: t("notifyBackendRetry"),
            handler: () => {
              void refresh()
            },
            variant: "solid",
          },
        ],
        persistent: true,
      })
    }
    if (status === "online" && previousStatus.current === "offline") {
      pushNotification({
        code: "api-online",
        kind: "success",
        title: t("notifyBackendOnlineTitle"),
        description: t("notifyBackendOnlineDescription"),
        autoDismissMs: 5_000,
      })
      if (offlineNotificationId.current) {
        dismissNotification(offlineNotificationId.current)
        offlineNotificationId.current = null
      }
    }
    previousStatus.current = status
  }, [dismissNotification, pushNotification, refresh, status, t])

  useEffect(() => {
    ensureStatusNotification()
  }, [ensureStatusNotification])

  const value = useMemo<NotificationContextValue>(
    () => ({
      notifications,
      pushNotification,
      dismissNotification,
      notifyUploadError,
      notifyJobFailure,
      notifyLimit,
    }),
    [
      notifications,
      pushNotification,
      dismissNotification,
      notifyUploadError,
      notifyJobFailure,
      notifyLimit,
    ],
  )

  return <NotificationContext.Provider value={value}>{children}</NotificationContext.Provider>
}

export const useNotifications = () => {
  const ctx = useContext(NotificationContext)
  if (!ctx) {
    throw new Error("useNotifications must be used within NotificationProvider")
  }
  return ctx
}
