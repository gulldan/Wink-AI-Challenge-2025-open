import type { QueryClient } from "@tanstack/react-query"
import type { Scene } from "@/api/generated/types"

type SceneData = {
  scene?: {
    shots?: Array<{ id: string }>
  }
}

export const updateSceneInCache = (
  queryClient: QueryClient,
  sceneId: string,
  taskId: string | undefined,
  updatedShotsById: Map<string, { id: string }>,
) => {
  queryClient.setQueryData<SceneData>(["scene", sceneId], (previous) => {
    if (!previous?.scene) return previous
    const shotList = previous.scene.shots ?? []
    const nextShots = shotList.map((shot) => updatedShotsById.get(shot.id) ?? shot)
    return { ...previous, scene: { ...previous.scene, shots: nextShots } }
  })

  queryClient.setQueryData<SceneData>(["storyboard-scene", sceneId], (previous) => {
    if (!previous?.scene) return previous
    const shotList = previous.scene.shots ?? []
    const nextShots = shotList.map((shot) => updatedShotsById.get(shot.id) ?? shot)
    return { ...previous, scene: { ...previous.scene, shots: nextShots } }
  })

  if (taskId) {
    queryClient.setQueryData<Scene[]>(["scenes", taskId], (previous) => {
      if (!Array.isArray(previous)) return previous
      return previous.map((scene) => {
        if (scene.id !== sceneId) return scene
        const shotList = scene.shots ?? []
        const nextShots = shotList.map((shot) => updatedShotsById.get(shot.id) ?? shot)
        return { ...scene, shots: nextShots }
      })
    })
  }
}
