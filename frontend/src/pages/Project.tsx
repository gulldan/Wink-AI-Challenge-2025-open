import { useMemo, useState } from "react"
import { useParams, useNavigate } from "react-router-dom"
import { Header } from "@/components/Header"
import { useLanguage } from "@/contexts/LanguageContext"
import { useMutation, useQueryClient } from "@tanstack/react-query"
import { generateStoryboard, selectScene } from "@/api"
import type { Scene as ApiScene } from "@/api/generated/types"
import type { UiQuality } from "@/api/transformers"
import { useApi } from "@/contexts/ApiProvider"
import { useNotifications } from "@/contexts/NotificationCenter"
import { isGatewayTimeoutError } from "@/utils/errorUtils"
import { SceneEntitiesDialog } from "@/components/SceneEntitiesDialog"
import type { SceneEntities } from "@/types/entities"
import { BackButton } from "@/components/BackButton"
import { LoadingView } from "@/components/LoadingView"
import { ProjectHeader } from "@/components/ProjectHeader"
import { SceneGrid } from "@/components/SceneGrid"
import { useTask, useScenes, useGenerations, useAutoRefresh } from "@/hooks"
import { QUALITY_TO_ENUM, countGenerationsByScene } from "@/utils"
import type { SceneCardStatus } from "@/components/SceneCard"

const Project = () => {
  const { id } = useParams()
  const navigate = useNavigate()
  const { t } = useLanguage()
  const { clients } = useApi()
  const { pushNotification } = useNotifications()
  const queryClient = useQueryClient()
  const [editingSceneId, setEditingSceneId] = useState<string | null>(null)
  const [pendingSceneId, setPendingSceneId] = useState<string | null>(null)

  const { query: taskQuery, task } = useTask(id)
  const { query: scenesQuery, scenes } = useScenes(id)
  const { generations } = useGenerations(id)

  const editingScene = editingSceneId ? scenes.find((scene) => scene.id === editingSceneId) : null
  const waitingForScenes = task?.status === "uploaded"
  const shouldAutoRefresh = Boolean(waitingForScenes && clients && id)

  useAutoRefresh({
    enabled: shouldAutoRefresh,
    callbacks: [taskQuery.refetch, scenesQuery.refetch],
  })

  const generationCounts = useMemo(() => countGenerationsByScene(generations), [generations])

  // Get processing statuses for all scenes
  const processingStatuses = useMemo(() => {
    const statuses: Record<
      string,
      { isStoryboardGenerating: boolean; isImageGenerating: boolean }
    > = {}
    scenes.forEach((scene) => {
      // We'll use individual hooks per scene, but for now initialize as false
      // The actual status will be fetched by SceneCard components
      statuses[scene.id] = { isStoryboardGenerating: false, isImageGenerating: false }
    })
    return statuses
  }, [scenes])

  const sceneStatuses = useMemo<Record<string, SceneCardStatus>>(() => {
    const map: Record<string, SceneCardStatus> = {}
    scenes.forEach((scene) => {
      const hasGenerations = (generationCounts[scene.id] ?? 0) > 0
      let statusLabel: SceneCardStatus = "unknown"
      if (pendingSceneId === scene.id) {
        statusLabel = "generating"
      } else if (hasGenerations) {
        statusLabel = "ready"
      } else if (task?.status === "uploaded") {
        statusLabel = "parsing"
      } else if (task?.status === "parsed") {
        statusLabel = "awaiting"
      } else {
        statusLabel = "unknown"
      }
      map[scene.id] = statusLabel
    })
    return map
  }, [scenes, generationCounts, pendingSceneId, task?.status])

  const selectSceneMutation = useMutation({
    mutationFn: (sceneId: string) => {
      if (!clients) throw new Error("API client is not ready")
      return selectScene(clients, id ?? "", sceneId)
    },
    onSuccess: (task) => {
      queryClient.setQueryData(["task", id], task)
      // Notifications are handled by backend
    },
    onError: () => {
      // Notifications are handled by backend
    },
  })

  const generationMutation = useMutation({
    mutationFn: ({ sceneId, quality }: { sceneId: string; quality: UiQuality }) => {
      if (!clients) throw new Error("API client is not ready")
      return clients.task.requestGeneration({
        taskId: id ?? "",
        sceneId,
        quality: QUALITY_TO_ENUM[quality],
      })
    },
    onMutate: ({ sceneId }) => {
      setPendingSceneId(sceneId)
      // Optimistically update status to show processing immediately
      queryClient.setQueryData(["sceneProcessingStatus", sceneId], {
        isStoryboardGenerating: false,
        isImageGenerating: true,
      })
    },
    onSuccess: (_, { sceneId }) => {
      queryClient.invalidateQueries({ queryKey: ["generations", id] })
      queryClient.invalidateQueries({ queryKey: ["sceneProcessingStatus", sceneId] })
      queryClient.invalidateQueries({ queryKey: ["scene", sceneId] })
      // Notifications are handled by backend
    },
    onError: (_error: unknown, { sceneId }) => {
      // Reset optimistic update on error and refresh status from backend
      queryClient.invalidateQueries({ queryKey: ["sceneProcessingStatus", sceneId] })
      queryClient.invalidateQueries({ queryKey: ["scene", sceneId] })
      // Notifications are handled by backend
    },
    onSettled: () => {
      setPendingSceneId(null)
    },
  })

  const requestStoryboardMutation = useMutation({
    mutationFn: (sceneId: string) => {
      if (!clients) throw new Error("API client is not ready")
      return generateStoryboard(clients, { sceneId, desiredShots: 0 })
    },
    onMutate: (sceneId) => {
      // Optimistically update status to show processing immediately
      queryClient.setQueryData(["sceneProcessingStatus", sceneId], {
        isStoryboardGenerating: true,
        isImageGenerating: false,
      })
    },
    onSuccess: (_, sceneId) => {
      queryClient.invalidateQueries({ queryKey: ["scene", sceneId] })
      queryClient.invalidateQueries({ queryKey: ["scenes", id] })
      queryClient.invalidateQueries({ queryKey: ["sceneProcessingStatus", sceneId] })
      // Notifications are handled by backend
    },
    onError: (error: unknown, sceneId) => {
      // Reset optimistic update on error and refresh status from backend
      // This ensures the button is unlocked
      queryClient.setQueryData(["sceneProcessingStatus", sceneId], {
        isStoryboardGenerating: false,
        isImageGenerating: false,
      })
      queryClient.invalidateQueries({ queryKey: ["sceneProcessingStatus", sceneId] })
      queryClient.invalidateQueries({ queryKey: ["scene", sceneId] })
      // Show notification for 504 Gateway Timeout errors
      if (isGatewayTimeoutError(error)) {
        pushNotification({
          code: `storyboard-timeout:${sceneId}`,
          kind: "error",
          title: t("notifyStoryboardTimeoutTitle"),
          description: t("notifyStoryboardTimeoutDescription"),
          persistent: false,
          autoDismissMs: 10_000,
        })
      }
      // Notifications are handled by backend for other errors
    },
    onSettled: (_, _error, sceneId) => {
      // Always ensure button is unlocked after mutation completes (success or error)
      if (sceneId) {
        queryClient.invalidateQueries({ queryKey: ["sceneProcessingStatus", sceneId] })
      }
    },
  })

  const updateSceneEntitiesMutation = useMutation({
    mutationFn: ({ sceneId, data }: { sceneId: string; data: SceneEntities }) => {
      if (!clients) throw new Error("API client is not ready")
      return clients.task.updateSceneEntities({
        sceneId,
        characters: data.characters,
        locations: data.locations,
        props: data.props,
        tone: data.tone,
        visualStyle: data.visualStyle,
        timeOfDay: data.timeOfDay,
      })
    },
    onSuccess: (updatedScene, variables) => {
      queryClient.setQueryData<ApiScene[]>(["scenes", id], (prev) => {
        if (!prev) return prev
        return prev.map((scene) => (scene.id === updatedScene.id ? updatedScene : scene))
      })
      // Notifications are handled by backend
      setEditingSceneId((current) => (current === variables.sceneId ? null : current))
    },
    onError: () => {
      // Notifications are handled by backend
    },
  })

  const handleSceneSelect = (sceneId: string) => {
    if (!id) return
    selectSceneMutation.mutate(sceneId)
  }

  const handleSceneView = (sceneId: string) => {
    navigate(`/scene-preview/${sceneId}`)
  }

  const handleSceneGeneration = (sceneId: string, quality: UiQuality) => {
    if (!id) return
    generationMutation.mutate({ sceneId, quality })
  }

  const handleRequestStoryboard = (sceneId: string) => {
    requestStoryboardMutation.mutate(sceneId)
  }

  const handleOpenEntities = (sceneId: string) => {
    setEditingSceneId(sceneId)
  }

  const handleSaveEntities = (sceneId: string, data: SceneEntities) => {
    updateSceneEntitiesMutation.mutate({ sceneId, data })
  }

  if (!clients) {
    return <LoadingView message={t("apiConnecting")} />
  }

  return (
    <div className="min-h-screen bg-slate-900/5">
      <Header />

      <main className="mx-auto flex w-full max-w-6xl flex-col gap-12 px-4 pb-12 pt-28 lg:px-6 lg:pb-16 lg:pt-36">
        <BackButton to="/" label={t("backToProjects")} />

        <ProjectHeader
          task={task}
          sceneCount={scenes.length}
          hasSelectedScene={Boolean(task?.selectedSceneId)}
        />

        <section className="space-y-4">
          <div className="space-y-1">
            <h2 className="text-xl font-semibold text-foreground md:text-2xl">
              {t("scenesTitle")}
            </h2>
            <p className="text-sm text-muted-foreground">{t("sceneListDescription")}</p>
          </div>

          <SceneGrid
            scenes={scenes}
            selectedSceneId={task?.selectedSceneId}
            sceneStatuses={sceneStatuses}
            generationCounts={generationCounts}
            processingStatuses={processingStatuses}
            isWaiting={waitingForScenes}
            onSelect={handleSceneSelect}
            onGenerate={handleSceneGeneration}
            onRequestStoryboard={handleRequestStoryboard}
            onView={handleSceneView}
            onEditEntities={handleOpenEntities}
          />
        </section>
      </main>

      <SceneEntitiesDialog
        open={Boolean(editingSceneId)}
        entities={
          editingScene
            ? {
                characters: editingScene.characters,
                locations: editingScene.locations,
                props: editingScene.props,
                tone: editingScene.tone,
                visualStyle: editingScene.visualStyle,
                timeOfDay: editingScene.timeOfDay,
              }
            : null
        }
        isSaving={updateSceneEntitiesMutation.isPending}
        onClose={() => setEditingSceneId(null)}
        onSave={(data) => {
          if (editingSceneId) {
            handleSaveEntities(editingSceneId, data)
          }
        }}
      />
    </div>
  )
}

export default Project
