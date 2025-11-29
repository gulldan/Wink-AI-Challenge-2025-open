import type { UiFrame, UiScene, UiGeneration } from "@/api/transformers"

export type FrameRecord = {
  id: string
  frame: UiFrame
  frameNumber: number
  title: string
  description: string
  notes: string
  imageUrl: string
  generation?: UiGeneration
}

export const buildFrameRecords = (
  frames: UiFrame[],
  scene: UiScene | null,
  generations: UiGeneration[],
  fallbackText: string,
): FrameRecord[] => {
  const ordered = frames
    .filter((frame) => {
      const metadata = frame.metadata ?? {}
      return !(typeof metadata.deleted === "boolean" && metadata.deleted)
    })
    .sort((a, b) => a.index - b.index)

  return ordered.map((frame, index) => {
    const relatedShot = scene?.shots?.find((shot) => shot.index === frame.index) ?? null
    const associatedGeneration = generations.find((gen) => gen.id === frame.generationId)
    const title =
      frame.title || relatedShot?.camera || relatedShot?.description || scene?.title || ""
    const description =
      frame.description || relatedShot?.action || relatedShot?.description || fallbackText
    const notes = frame.notes || relatedShot?.notes || ""
    const imageUrl = frame.imageUrl || associatedGeneration?.imageUrl || ""

    return {
      id: frame.id,
      frame,
      frameNumber: index + 1,
      title,
      description,
      notes,
      imageUrl,
      generation: associatedGeneration,
    }
  })
}
