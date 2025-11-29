import { Loader2 } from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"
import { SceneCard, type SceneCardStatus } from "@/components/SceneCard"
import type { UiScene, UiQuality } from "@/api/transformers"
import { useSceneProcessingStatus } from "@/hooks"

interface SceneGridProps {
  scenes: UiScene[]
  selectedSceneId: string | undefined
  sceneStatuses: Record<string, SceneCardStatus>
  generationCounts: Record<string, number>
  processingStatuses?: Record<
    string,
    { isStoryboardGenerating: boolean; isImageGenerating: boolean }
  >
  isWaiting: boolean
  onSelect: (sceneId: string) => void
  onGenerate: (sceneId: string, quality: UiQuality) => void
  onRequestStoryboard: (sceneId: string) => void
  onView: (sceneId: string) => void
  onEditEntities: (sceneId: string) => void
}

export const SceneGrid = ({
  scenes,
  selectedSceneId,
  sceneStatuses,
  generationCounts,
  processingStatuses = {},
  isWaiting,
  onSelect,
  onGenerate,
  onRequestStoryboard,
  onView,
  onEditEntities,
}: SceneGridProps) => {
  const { t } = useLanguage()

  if (scenes.length === 0) {
    return (
      <div className="rounded-2xl border border-dashed border-border/70 bg-white/70 p-10 text-center text-sm text-muted-foreground">
        {isWaiting ? (
          <div className="flex flex-col items-center gap-3">
            <Loader2 className="h-6 w-6 animate-spin text-primary" />
            <div>
              <p className="text-base font-semibold text-foreground">{t("parsingInProgress")}</p>
              <p className="text-xs text-muted-foreground">{t("parsingStatusHint")}</p>
            </div>
          </div>
        ) : (
          t("noScenesYet")
        )}
      </div>
    )
  }

  return (
    <div className="grid gap-5 md:grid-cols-2 xl:grid-cols-3">
      {scenes.map((scene, index) => (
        <SceneCardWithStatus
          key={scene.id}
          scene={scene}
          index={index}
          isSelected={scene.id === selectedSceneId}
          onSelect={onSelect}
          onGenerate={onGenerate}
          onRequestStoryboard={onRequestStoryboard}
          onView={onView}
          onEditEntities={onEditEntities}
          generationCount={generationCounts[scene.id] ?? 0}
          status={sceneStatuses[scene.id] ?? "unknown"}
          hasShots={scene.shots.length > 0}
          fallbackProcessingStatus={processingStatuses[scene.id]}
        />
      ))}
    </div>
  )
}

// Separate component to use hook properly
const SceneCardWithStatus = ({
  scene,
  index,
  isSelected,
  onSelect,
  onGenerate,
  onRequestStoryboard,
  onView,
  onEditEntities,
  generationCount,
  status,
  hasShots,
  fallbackProcessingStatus,
}: {
  scene: UiScene
  index: number
  isSelected: boolean
  onSelect: (sceneId: string) => void
  onGenerate: (sceneId: string, quality: UiQuality) => void
  onRequestStoryboard: (sceneId: string) => void
  onView: (sceneId: string) => void
  onEditEntities: (sceneId: string) => void
  generationCount: number
  status: SceneCardStatus
  hasShots: boolean
  fallbackProcessingStatus?: { isStoryboardGenerating: boolean; isImageGenerating: boolean }
}) => {
  const { data: statusData } = useSceneProcessingStatus(scene.id)
  const isStoryboardGenerating =
    statusData?.isStoryboardGenerating ?? fallbackProcessingStatus?.isStoryboardGenerating ?? false
  const isImageGenerating =
    statusData?.isImageGenerating ?? fallbackProcessingStatus?.isImageGenerating ?? false

  return (
    <SceneCard
      scene={scene}
      index={index}
      isSelected={isSelected}
      onSelect={onSelect}
      onGenerate={onGenerate}
      onRequestStoryboard={onRequestStoryboard}
      onView={onView}
      onEditEntities={onEditEntities}
      generationCount={generationCount}
      status={status}
      hasShots={hasShots}
      isStoryboardGenerating={isStoryboardGenerating}
      isImageGenerating={isImageGenerating}
    />
  )
}
