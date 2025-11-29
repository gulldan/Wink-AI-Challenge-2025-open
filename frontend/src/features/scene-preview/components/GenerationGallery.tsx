import { Link2, MessageSquare } from "lucide-react"
import type { UiGeneration } from "@/api/transformers"
import { QUALITY_LABEL_KEYS } from "../utils/constants"

export interface GenerationGalleryProps {
  generations: UiGeneration[]
  selectedId: string | null
  onSelect: (id: string) => void
  onComment: (id: string) => void
  onCopyLink: (url: string) => void
  commentCount: (id: string) => number
  t: (key: string) => string
}

export const GenerationGallery = ({
  generations,
  selectedId,
  onSelect,
  onComment,
  onCopyLink,
  commentCount,
  t,
}: GenerationGalleryProps) => {
  return (
    <div className="rounded-2xl border border-border/60 bg-white p-5 shadow-sm">
      <div className="flex flex-wrap items-center justify-between gap-3">
        <div>
          <h2 className="text-sm font-semibold uppercase tracking-[0.3em] text-muted-foreground">
            {t("galleryTitle")}
          </h2>
          <p className="text-xs text-muted-foreground">{t("gallerySubtitle")}</p>
        </div>
        <span className="text-xs text-muted-foreground">
          {generations.length} {t("sceneGenerations")}
        </span>
      </div>
      <div className="mt-4 grid gap-4 md:grid-cols-2">
        {generations.map((item) => {
          const isActive = item.id === selectedId
          const count = commentCount(item.id)
          return (
            <div
              key={item.id}
              className={`rounded-2xl border p-3 transition ${
                isActive
                  ? "border-primary bg-primary/5 shadow-lg shadow-primary/20"
                  : "border-border/70 bg-white hover:border-primary/40"
              }`}
            >
              <button
                type="button"
                onClick={() => onSelect(item.id)}
                className="block overflow-hidden rounded-xl border border-border/60"
              >
                <img
                  src={item.imageUrl}
                  alt={t("storyboardFor") ?? "Storyboard"}
                  className="h-40 w-full object-cover"
                />
              </button>
              <div className="mt-3 flex items-center justify-between text-xs text-muted-foreground">
                <span className="font-semibold text-foreground">
                  {t(QUALITY_LABEL_KEYS[item.quality])}
                </span>
                <span>#{item.id.slice(-4)}</span>
              </div>
              <div className="mt-2 flex flex-wrap gap-2 text-xs">
                <button
                  type="button"
                  onClick={() => onComment(item.id)}
                  className="inline-flex flex-1 items-center justify-center gap-2 rounded-full border border-border px-3 py-1 text-foreground transition hover:border-primary"
                >
                  <MessageSquare className="h-3.5 w-3.5" strokeWidth={2} />
                  {t("galleryComment")}
                  {count > 0 && (
                    <span className="rounded-full bg-muted px-2 text-[0.65rem] font-semibold">
                      {count}
                    </span>
                  )}
                </button>
                <button
                  type="button"
                  onClick={() => onCopyLink(item.imageUrl)}
                  className="inline-flex flex-1 items-center justify-center gap-1 rounded-full border border-border px-3 py-1 text-foreground transition hover:border-primary"
                >
                  <Link2 className="h-3.5 w-3.5" strokeWidth={2} />
                  {t("galleryCopyLink")}
                </button>
              </div>
            </div>
          )
        })}
      </div>
    </div>
  )
}
