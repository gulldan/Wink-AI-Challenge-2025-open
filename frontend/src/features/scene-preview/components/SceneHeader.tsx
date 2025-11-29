import { Clapperboard } from "lucide-react"
import type { UiScene } from "@/api/transformers"

export interface SceneHeaderProps {
  scene: UiScene
  shotCount: number
  t: (key: string) => string
}

export const SceneHeader = ({ scene, shotCount, t }: SceneHeaderProps) => {
  return (
    <div className="space-y-2">
      <p className="text-[0.65rem] font-semibold uppercase tracking-[0.35em] text-slate-500">
        {t("sceneLabel")} #{scene.index + 1}
      </p>
      <h1 className="text-xl font-semibold leading-snug text-foreground md:text-2xl">
        {scene.title}
      </h1>
      <div className="flex flex-wrap gap-2 text-xs text-muted-foreground">
        <span className="inline-flex items-center gap-2 rounded-full bg-slate-900/5 px-3 py-1 font-medium text-foreground">
          <Clapperboard className="h-4 w-4" strokeWidth={2} />
          {shotCount} {t("frames")}
        </span>
      </div>
    </div>
  )
}
