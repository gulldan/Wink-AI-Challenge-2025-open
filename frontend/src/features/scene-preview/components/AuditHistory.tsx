import { useState } from "react"
import type { AuditTab } from "../types"

export interface AuditEvent {
  id: string
  updatedBy: string
  createdAt: string
  version: number
  summary: string
}

export interface AuditHistoryProps {
  shotEvents: AuditEvent[]
  sceneEvents: AuditEvent[]
  shotSelected: boolean
  isLoadingShot: boolean
  isLoadingScene: boolean
  t: (key: string) => string
}

export const AuditHistory = ({
  shotEvents,
  sceneEvents,
  shotSelected,
  isLoadingShot,
  isLoadingScene,
  t,
}: AuditHistoryProps) => {
  const [activeTab, setActiveTab] = useState<AuditTab>("shot")

  return (
    <div className="rounded-2xl border border-border/60 bg-white p-5 shadow-sm">
      <div className="flex items-center gap-2 border-b border-border/60 pb-3">
        <button
          type="button"
          onClick={() => setActiveTab("shot")}
          className={`px-3 py-1.5 text-sm font-medium transition rounded-lg ${
            activeTab === "shot"
              ? "bg-primary text-primary-foreground"
              : "text-muted-foreground hover:text-foreground"
          }`}
        >
          {t("shotAuditTitle")}
        </button>
        <button
          type="button"
          onClick={() => setActiveTab("scene")}
          className={`px-3 py-1.5 text-sm font-medium transition rounded-lg ${
            activeTab === "scene"
              ? "bg-primary text-primary-foreground"
              : "text-muted-foreground hover:text-foreground"
          }`}
        >
          {t("sceneAuditTitle")}
        </button>
      </div>

      {activeTab === "shot" ? (
        shotSelected ? (
          shotEvents.length > 0 ? (
            <ul className="mt-3 space-y-2 text-xs text-muted-foreground">
              {shotEvents.map((event) => (
                <li key={event.id} className="rounded-xl border border-border/60 bg-slate-50 p-3">
                  <div className="flex flex-wrap items-center justify-between gap-2 text-[0.7rem] font-medium text-foreground">
                    <span>{event.updatedBy}</span>
                    <span className="text-muted-foreground">
                      {new Date(event.createdAt).toLocaleString()}
                    </span>
                  </div>
                  <p className="mt-2 text-xs leading-relaxed text-foreground">{event.summary}</p>
                </li>
              ))}
            </ul>
          ) : (
            <p className="mt-3 text-xs text-muted-foreground">
              {isLoadingShot ? t("loading") : t("shotAuditEmpty")}
            </p>
          )
        ) : (
          <p className="mt-3 text-xs text-muted-foreground">{t("shotAuditNoSelection")}</p>
        )
      ) : sceneEvents.length > 0 ? (
        <ul className="mt-3 space-y-2 text-xs text-muted-foreground">
          {sceneEvents.map((event) => (
            <li key={event.id} className="rounded-xl border border-border/60 bg-slate-50 p-3">
              <div className="flex flex-wrap items-center justify-between gap-2 text-[0.7rem] font-medium text-foreground">
                <span>{event.updatedBy}</span>
                <span className="text-muted-foreground">
                  {new Date(event.createdAt).toLocaleString()}
                </span>
              </div>
              <p className="mt-2 text-xs leading-relaxed text-foreground">{event.summary}</p>
            </li>
          ))}
        </ul>
      ) : (
        <p className="mt-3 text-xs text-muted-foreground">
          {isLoadingScene ? t("loading") : t("sceneAuditEmpty")}
        </p>
      )}
    </div>
  )
}
