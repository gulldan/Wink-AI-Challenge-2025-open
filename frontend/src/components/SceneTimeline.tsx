import { useState, useRef } from "react"
import { motion } from "framer-motion"
import { useNavigate } from "react-router-dom"
import { useLanguage } from "@/contexts/LanguageContext"
import { Badge } from "@/components/ui/badge"
import { ChevronLeft, ChevronRight } from "lucide-react"

interface TimelineScene {
  id: string
  description: string
  thumbnail: string
  complexity: "low" | "medium" | "high"
  frameCount: number
}

interface SceneTimelineProps {
  scenes: TimelineScene[]
  currentSceneId?: string
}

export const SceneTimeline = ({ scenes, currentSceneId }: SceneTimelineProps) => {
  const navigate = useNavigate()
  const { t } = useLanguage()
  const scrollContainerRef = useRef<HTMLDivElement>(null)
  const [hoveredScene, setHoveredScene] = useState<string | null>(null)

  const complexityConfig = {
    low: { label: t("simple"), color: "bg-green-50 text-green-700 border-green-200" },
    medium: { label: t("medium"), color: "bg-yellow-50 text-yellow-700 border-yellow-200" },
    high: { label: t("complex"), color: "bg-red-50 text-red-700 border-red-200" },
  }

  const scroll = (direction: "left" | "right") => {
    if (scrollContainerRef.current) {
      const scrollAmount = 300
      scrollContainerRef.current.scrollBy({
        left: direction === "left" ? -scrollAmount : scrollAmount,
        behavior: "smooth",
      })
    }
  }

  return (
    <div className="relative space-y-4 rounded-2xl border border-border/40 bg-white/50 p-6 backdrop-blur-xl">
      <div className="flex items-center justify-between">
        <div>
          <h2 className="text-xl font-semibold tracking-tight">{t("timeline")}</h2>
          <p className="mt-1 text-sm text-muted-foreground">
            {scenes.length} {t("scenes")}
          </p>
        </div>

        {/* Navigation Arrows */}
        <div className="flex gap-2">
          <button
            type="button"
            onClick={() => scroll("left")}
            className="flex h-8 w-8 items-center justify-center rounded-lg border border-border/40 bg-white/50 transition-all hover:border-border/60 hover:bg-white"
          >
            <ChevronLeft className="h-4 w-4" strokeWidth={2} />
          </button>
          <button
            type="button"
            onClick={() => scroll("right")}
            className="flex h-8 w-8 items-center justify-center rounded-lg border border-border/40 bg-white/50 transition-all hover:border-border/60 hover:bg-white"
          >
            <ChevronRight className="h-4 w-4" strokeWidth={2} />
          </button>
        </div>
      </div>

      {/* Timeline Track */}
      <div className="relative">
        {/* Progress Line */}
        <div className="absolute left-0 right-0 top-1/2 h-1 -translate-y-1/2 bg-border/20" />

        {/* Scrollable Timeline */}
        <div
          ref={scrollContainerRef}
          className="relative flex gap-2 overflow-x-auto pb-2 scrollbar-thin scrollbar-thumb-border/40 scrollbar-track-transparent"
          style={{ scrollbarGutter: "stable" }}
        >
          {scenes.map((scene, index) => {
            const isActive = currentSceneId === scene.id
            const isHovered = hoveredScene === scene.id

            return (
              <motion.div
                key={scene.id}
                initial={{ opacity: 0, scale: 0.9 }}
                animate={{ opacity: 1, scale: 1 }}
                transition={{ delay: index * 0.03, duration: 0.2 }}
                className="relative flex-shrink-0"
                onMouseEnter={() => setHoveredScene(scene.id)}
                onMouseLeave={() => setHoveredScene(null)}
              >
                {/* Hover Preview Card */}
                {isHovered && (
                  <motion.div
                    initial={{ opacity: 0, y: 10, scale: 0.95 }}
                    animate={{ opacity: 1, y: 0, scale: 1 }}
                    exit={{ opacity: 0, y: 10, scale: 0.95 }}
                    transition={{ duration: 0.15 }}
                    className="absolute bottom-full left-1/2 z-10 mb-3 w-64 -translate-x-1/2"
                  >
                    <div className="overflow-hidden rounded-xl border border-border/40 bg-white shadow-lg backdrop-blur-xl">
                      <img
                        src={scene.thumbnail}
                        alt={scene.description}
                        className="aspect-video w-full object-cover"
                      />
                      <div className="p-3">
                        <div className="mb-2 flex items-center gap-2">
                          <span className="text-xs font-semibold text-muted-foreground">
                            Сцена #{index + 1}
                          </span>
                          <Badge
                            className={`${complexityConfig[scene.complexity].color} border text-xs`}
                          >
                            {complexityConfig[scene.complexity].label}
                          </Badge>
                        </div>
                        <p className="line-clamp-2 text-sm leading-tight">{scene.description}</p>
                        <p className="mt-2 text-xs text-muted-foreground">
                          {scene.frameCount} {t("frames")}
                        </p>
                      </div>
                    </div>
                    {/* Arrow pointer */}
                    <div className="absolute left-1/2 top-full h-0 w-0 -translate-x-1/2 border-8 border-transparent border-t-white" />
                  </motion.div>
                )}

                {/* Timeline Thumbnail */}
                <button
                  type="button"
                  onClick={() => navigate(`/storyboard/${scene.id}`)}
                  className={`group relative overflow-hidden rounded-lg transition-all ${
                    isActive
                      ? "ring-2 ring-primary ring-offset-2 ring-offset-background"
                      : "hover:ring-2 hover:ring-border/60"
                  }`}
                  style={{ width: "120px", height: "68px" }}
                >
                  <img
                    src={scene.thumbnail}
                    alt={`Scene ${index + 1}`}
                    className={`h-full w-full object-cover transition-all ${
                      isActive ? "brightness-100" : "brightness-90 group-hover:brightness-100"
                    }`}
                  />

                  {/* Scene Number */}
                  <div className="absolute left-1.5 top-1.5 rounded bg-black/70 px-1.5 py-0.5 text-xs font-semibold text-white backdrop-blur-sm">
                    {index + 1}
                  </div>

                  {/* Active Indicator */}
                  {isActive && (
                    <motion.div
                      layoutId="activeScene"
                      className="absolute inset-0 border-2 border-primary"
                      transition={{ type: "spring", stiffness: 300, damping: 30 }}
                    />
                  )}

                  {/* Frame Count */}
                  <div className="absolute bottom-1 right-1 rounded bg-black/70 px-1.5 py-0.5 text-[10px] font-medium text-white backdrop-blur-sm">
                    {scene.frameCount}
                  </div>
                </button>
              </motion.div>
            )
          })}
        </div>
      </div>
    </div>
  )
}
