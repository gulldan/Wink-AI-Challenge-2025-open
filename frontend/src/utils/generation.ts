import type { UiGeneration } from "@/api/transformers"

export const groupGenerationsByScene = (
  generations: UiGeneration[],
): Record<string, UiGeneration[]> => {
  const groups: Record<string, UiGeneration[]> = {}

  generations.forEach((generation) => {
    if (!groups[generation.sceneId]) {
      groups[generation.sceneId] = []
    }
    groups[generation.sceneId].push(generation)
  })

  return groups
}

export const countGenerationsByScene = (generations: UiGeneration[]): Record<string, number> => {
  const counts: Record<string, number> = {}

  generations.forEach((generation) => {
    counts[generation.sceneId] = (counts[generation.sceneId] ?? 0) + 1
  })

  return counts
}

export const filterGenerationsByScene = (
  generations: UiGeneration[],
  sceneId: string,
): UiGeneration[] => {
  return generations.filter((generation) => generation.sceneId === sceneId)
}
