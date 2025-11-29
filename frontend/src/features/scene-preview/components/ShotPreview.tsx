import { Camera, ChevronLeft, ChevronRight, RefreshCw } from "lucide-react"
import type { UiShot } from "@/api/transformers"
import { getFrameAccent } from "../utils/helpers"

export interface ShotPreviewProps {
  shot: UiShot | null
  shots: UiShot[]
  selectedIndex: number
  frameImage: string | null
  onSelect: (shotId: string) => void
  onNavigate: (direction: "previous" | "next") => void
  canGoPrevious: boolean
  canGoNext: boolean
  isImageLoading: boolean
  t: (key: string) => string
}

export const ShotPreview = ({
  shot,
  shots,
  selectedIndex,
  frameImage,
  onSelect,
  onNavigate,
  canGoPrevious,
  canGoNext,
  isImageLoading,
  t,
}: ShotPreviewProps) => {
  if (!shot) {
    return (
      <div className="flex h-[min(85vh,720px)] w-full items-center justify-center rounded-2xl border border-border/60 bg-slate-900/5 text-sm font-medium text-muted-foreground">
        {t("noShotsYet")}
      </div>
    )
  }

  return (
    <div>
      <div className="group relative overflow-hidden rounded-2xl border border-border/60 bg-gradient-to-br text-white shadow-sm">
        <div
          className="relative flex h-[min(85vh,720px)] w-full items-stretch overflow-hidden"
          style={{
            backgroundImage: frameImage ? `url(${frameImage})` : undefined,
            backgroundSize: "cover",
            backgroundPosition: "center",
            backgroundColor: frameImage ? "#000" : undefined,
          }}
        >
          {!frameImage && (
            <div
              className={`absolute inset-0 bg-gradient-to-br ${getFrameAccent(
                selectedIndex > -1 ? selectedIndex : 0,
              )}`}
            />
          )}
          <div
            className="pointer-events-none absolute inset-0 bg-black/40 transition-opacity duration-200 group-hover:bg-black/60"
            aria-hidden="true"
          />
          <div
            className="relative z-10 flex w-full flex-col justify-between p-8 pb-28 text-white/80 transition group-hover:text-white"
            style={{ textShadow: "0 1px 3px rgba(0,0,0,0.5)" }}
          >
            <span className="inline-flex items-center gap-2 text-xs font-semibold uppercase tracking-[0.3em]">
              {t("frameNumber")}
              <span className="text-base font-bold">{selectedIndex + 1}</span>
              {shot.camera && (
                <span className="inline-flex items-center gap-1 text-[0.65rem] font-medium">
                  <Camera className="h-3 w-3" strokeWidth={2} />
                  {shot.camera}
                </span>
              )}
            </span>
            <div className="space-y-2">
              <p className="text-sm font-semibold leading-snug">
                {shot.description || t("shotLabel")}
              </p>
              {shot.action && <p className="text-xs text-white/90">{shot.action}</p>}
              {shot.notes && <p className="text-[0.6rem] text-white/80">{shot.notes}</p>}
            </div>
          </div>
          {isImageLoading && (
            <div className="absolute inset-0 z-10 flex flex-col items-center justify-center gap-3 text-sm text-white/80">
              <RefreshCw className="h-6 w-6 animate-spin text-white" strokeWidth={2} />
              <span>{t("generatingImage")}</span>
            </div>
          )}
          <div className="pointer-events-none absolute inset-0 z-20 flex justify-between">
            <button
              type="button"
              onClick={() => onNavigate("previous")}
              disabled={!canGoPrevious}
              aria-label={t("previousFrame")}
              className="pointer-events-auto flex h-full w-16 items-center justify-center border-r border-white/10 bg-black/10 text-white transition hover:bg-black/30 disabled:cursor-not-allowed disabled:opacity-30"
            >
              <ChevronLeft className="h-5 w-5" strokeWidth={2} />
            </button>
            <button
              type="button"
              onClick={() => onNavigate("next")}
              disabled={!canGoNext}
              aria-label={t("nextFrame")}
              className="pointer-events-auto flex h-full w-16 items-center justify-center border-l border-white/10 bg-black/10 text-white transition hover:bg-black/30 disabled:cursor-not-allowed disabled:opacity-30"
            >
              <ChevronRight className="h-5 w-5" strokeWidth={2} />
            </button>
          </div>
          <div className="pointer-events-auto absolute inset-x-8 bottom-4 z-30 flex gap-2 overflow-x-auto pb-1">
            {shots.map((s, index) => {
              const isActive = s.id === shot.id
              return (
                <button
                  key={s.id}
                  type="button"
                  onClick={() => onSelect(s.id)}
                  className={`h-12 w-12 rounded-2xl border border-white/40 transition focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-white ${
                    isActive ? "bg-white/90 opacity-100" : "bg-white/30 opacity-40 hover:opacity-90"
                  }`}
                  title={`${t("frameNumber")} ${index + 1}`}
                >
                  <span className="sr-only">
                    {t("frameNumber")} {index + 1}
                  </span>
                </button>
              )
            })}
          </div>
        </div>
      </div>
    </div>
  )
}
