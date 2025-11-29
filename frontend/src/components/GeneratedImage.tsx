import { Download, Pencil, Play } from "lucide-react"
import { useNavigate } from "react-router-dom"
import { useLanguage } from "@/contexts/LanguageContext"
import type { UiGeneration, UiQuality } from "@/api/transformers"

interface GeneratedImageProps {
  image: UiGeneration & { sceneTitle?: string }
}

const qualityLabel = (t: (key: string) => string, quality: UiQuality) => {
  switch (quality) {
    case "great":
      return t("qualityGreat")
    case "ok":
      return t("qualityOk")
    case "bad":
      return t("qualityBad")
    default:
      return t("qualityUnset")
  }
}

export const GeneratedImage = ({ image }: GeneratedImageProps) => {
  const { t } = useLanguage()
  const navigate = useNavigate()

  return (
    <article className="flex h-full flex-col gap-4 rounded-lg border border-border bg-white p-4 shadow-sm">
      <div className="relative aspect-video overflow-hidden rounded-md bg-muted">
        <img
          src={image.imageUrl}
          alt={image.sceneTitle ?? "Storyboard"}
          className="h-full w-full object-cover"
        />
        <span className="absolute left-3 top-3 rounded-full bg-white/90 px-3 py-1 text-xs font-medium text-muted-foreground shadow-sm">
          {qualityLabel(t, image.quality)}
        </span>
      </div>

      <p className="text-sm text-muted-foreground line-clamp-2">
        {image.sceneTitle ?? t("storyboardFor")}
      </p>

      <div className="mt-auto flex flex-wrap gap-2">
        <button
          type="button"
          onClick={() => navigate(`/editor/${image.id}`)}
          className="inline-flex flex-1 items-center justify-center gap-2 rounded-md border border-border px-3 py-2 text-sm font-medium text-foreground transition-colors hover:border-primary"
        >
          <Pencil className="h-4 w-4" strokeWidth={2} />
          {t("edit")}
        </button>
        <button
          type="button"
          onClick={() => navigate(`/animator/${image.id}`)}
          className="inline-flex flex-1 items-center justify-center gap-2 rounded-md bg-primary px-3 py-2 text-sm font-medium text-primary-foreground transition-colors hover:bg-primary/90"
        >
          <Play className="h-4 w-4" strokeWidth={2} />
          {t("animate")}
        </button>
        <button
          type="button"
          className="inline-flex items-center justify-center gap-2 rounded-md border border-border px-3 py-2 text-sm text-muted-foreground transition-colors hover:border-primary"
        >
          <Download className="h-4 w-4" strokeWidth={2} />
        </button>
      </div>
    </article>
  )
}
