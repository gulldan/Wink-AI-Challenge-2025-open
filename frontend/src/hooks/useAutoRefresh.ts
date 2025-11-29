import { useEffect } from "react"

type UseAutoRefreshOptions = {
  enabled: boolean
  interval?: number
  callbacks: Array<() => void | Promise<void>>
}

export const useAutoRefresh = ({ enabled, interval = 2500, callbacks }: UseAutoRefreshOptions) => {
  useEffect(() => {
    if (!enabled) return

    const timer = window.setInterval(() => {
      callbacks.forEach((callback) => void callback())
    }, interval)

    return () => window.clearInterval(timer)
  }, [enabled, interval, callbacks])
}
