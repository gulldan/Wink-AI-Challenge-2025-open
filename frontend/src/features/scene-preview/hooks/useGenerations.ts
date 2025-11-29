import { useMemo } from "react"
import { useQuery } from "@tanstack/react-query"
import { loadGenerations, toUiGeneration } from "@/api"
import type { UiGeneration, UiQuality } from "@/api/transformers"
import type { ApiClients } from "@/contexts/ApiProvider"

const uiQualityOrder: Record<UiQuality, number> = { unset: 0, bad: 1, ok: 2, great: 3 }

export interface UseGenerationsOptions {
  clients: ApiClients | null
  taskId: string
  sceneId: string
}

export const useGenerations = ({ clients, taskId, sceneId }: UseGenerationsOptions) => {
  const generationsQuery = useQuery({
    queryKey: ["generations", taskId],
    queryFn: async () => {
      if (!clients || !taskId) return []
      return loadGenerations(clients, taskId)
    },
    enabled: Boolean(clients && taskId),
    staleTime: 30_000,
  })

  const sceneGenerations = useMemo<UiGeneration[]>(() => {
    if (!sceneId) return []
    return (generationsQuery.data ?? [])
      .filter((item) => item.sceneId === sceneId)
      .map((item) => toUiGeneration(item))
      .sort((a, b) => uiQualityOrder[a.quality] - uiQualityOrder[b.quality])
  }, [generationsQuery.data, sceneId])

  const generationsByQuality = useMemo<Record<UiQuality, UiGeneration[]>>(() => {
    const map: Record<UiQuality, UiGeneration[]> = {
      unset: [],
      bad: [],
      ok: [],
      great: [],
    }
    sceneGenerations.forEach((generation) => {
      map[generation.quality] = [...map[generation.quality], generation]
    })
    return map
  }, [sceneGenerations])

  return {
    generationsQuery,
    generations: sceneGenerations,
    generationsByQuality,
  }
}
