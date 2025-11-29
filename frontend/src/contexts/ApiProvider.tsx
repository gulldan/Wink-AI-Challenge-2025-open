import {
  createContext,
  useCallback,
  useContext,
  useEffect,
  useMemo,
  useState,
  type ReactNode,
} from "react"
import { createGrpcClients, healthRequest, type ApiClients } from "@/api"

type ApiStatus = "checking" | "online" | "offline"

interface ApiContextValue {
  clients: ApiClients | null
  status: ApiStatus
  error: Error | null
  refresh: () => Promise<void>
}

const ApiContext = createContext<ApiContextValue | undefined>(undefined)

const API_BASE_URL = import.meta.env.VITE_API_BASE_URL

export const ApiProvider = ({ children }: { children: ReactNode }) => {
  const [clients, setClients] = useState<ApiClients | null>(null)
  const [status, setStatus] = useState<ApiStatus>(() => (API_BASE_URL ? "checking" : "offline"))
  const [error, setError] = useState<Error | null>(null)

  const establishConnection = useCallback(async () => {
    if (!API_BASE_URL) {
      setStatus("offline")
      setError(new Error("VITE_API_BASE_URL is not configured"))
      return
    }

    setStatus("checking")
    setError(null)

    try {
      const grpcClients = createGrpcClients(API_BASE_URL)
      await grpcClients.upload.health(healthRequest)
      setClients(grpcClients)
      setStatus("online")
    } catch (err) {
      console.error("Backend health check failed", err)
      setClients(null)
      setStatus("offline")
      setError(err instanceof Error ? err : new Error("Unknown error"))
    }
  }, [])

  useEffect(() => {
    void establishConnection()
  }, [establishConnection])

  const value = useMemo<ApiContextValue>(
    () => ({
      clients,
      status,
      error,
      refresh: establishConnection,
    }),
    [clients, status, error, establishConnection],
  )

  return <ApiContext.Provider value={value}>{children}</ApiContext.Provider>
}

export const useApi = () => {
  const context = useContext(ApiContext)
  if (!context) {
    throw new Error("useApi must be used within ApiProvider")
  }
  return context
}
