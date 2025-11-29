import { useEffect, useMemo, useState } from "react"
import { useNavigate, useParams } from "react-router-dom"
import { Header } from "@/components/Header"
import { useApi } from "@/contexts/ApiProvider"
import { useLanguage } from "@/contexts/LanguageContext"
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query"
import {
  findSceneById,
  listFrames,
  loadGenerations,
  reorderFrames,
  toUiFrame,
  toUiGeneration,
  toUiScene,
} from "@/api"
import type { UiFrame, UiGeneration } from "@/api/transformers"
import { toast } from "sonner"
import {
  DndContext,
  KeyboardSensor,
  PointerSensor,
  closestCenter,
  type DragEndEvent,
  useSensor,
  useSensors,
} from "@dnd-kit/core"
import { SortableContext, arrayMove, sortableKeyboardCoordinates } from "@dnd-kit/sortable"
import { StoryboardVisualCard } from "@/components/StoryboardVisualCard"
import { StoryboardListItem } from "@/components/StoryboardListItem"
import { Button } from "@/components/ui/button"
import { ToggleGroup, ToggleGroupItem } from "@/components/ui/toggle-group"
import {
  ArrowLeft,
  ChevronRight,
  CircleCheck,
  CircleDashed,
  ClipboardEdit,
  Film,
  History,
  PlayCircle,
} from "lucide-react"

type ViewMode = "visual" | "list"

type FrameRecord = {
  id: string
  frame: UiFrame
  frameNumber: number
  title: string
  description: string
  notes: string
  imageUrl: string
  generation?: UiGeneration
}

const qualityLabelKey: Record<number, string> = {
  0: "qualityUnset",
  1: "qualityBad",
  2: "qualityOk",
  3: "qualityGreat",
}

const Storyboard = () => {
  const { id } = useParams()
  const navigate = useNavigate()
  const { clients } = useApi()
  const { t } = useLanguage()
  const sceneId = id ?? ""
  const queryClient = useQueryClient()

  const sceneQuery = useQuery({
    queryKey: ["storyboard-scene", sceneId],
    queryFn: async () => {
      if (!clients || !sceneId) return null
      return findSceneById(clients, sceneId)
    },
    enabled: Boolean(clients && sceneId),
  })

  const taskId = sceneQuery.data?.taskId ?? ""
  const scene = useMemo(() => {
    if (!sceneQuery.data?.scene) return null
    return toUiScene(sceneQuery.data.scene)
  }, [sceneQuery.data?.scene])

  const generationsQuery = useQuery({
    queryKey: ["storyboard-generations", taskId],
    queryFn: async () => {
      if (!clients || !taskId) return []
      return loadGenerations(clients, taskId)
    },
    enabled: Boolean(clients && taskId),
    staleTime: 30_000,
  })

  const sceneGenerations = useMemo(() => {
    if (!sceneId) return []
    return (generationsQuery.data ?? [])
      .filter((item) => item.sceneId === sceneId)
      .map((item) => toUiGeneration(item))
  }, [generationsQuery.data, sceneId])

  const framesQuery = useQuery({
    queryKey: ["storyboard-frames", sceneId],
    queryFn: async () => {
      if (!clients || !sceneId) return []
      return listFrames(clients, sceneId)
    },
    enabled: Boolean(clients && sceneId),
  })

  const [frames, setFrames] = useState<FrameRecord[]>([])
  const [selectedFrameId, setSelectedFrameId] = useState<string | null>(null)
  const [viewMode, setViewMode] = useState<ViewMode>("visual")

  useEffect(() => {
    if (!scene) {
      setFrames([])
      setSelectedFrameId(null)
      return
    }
  }, [scene])

  useEffect(() => {
    const rawFrames = (framesQuery.data ?? []).map((frame) => toUiFrame(frame))
    const ordered = rawFrames
      .filter((frame) => {
        const metadata = frame.metadata ?? {}
        return !(typeof metadata.deleted === "boolean" && metadata.deleted)
      })
      .sort((a, b) => a.index - b.index)

    const nextFrames: FrameRecord[] = ordered.map((frame, index) => {
      const relatedShot = scene?.shots?.find((shot) => shot.index === frame.index) ?? null
      const associatedGeneration = sceneGenerations.find((gen) => gen.id === frame.generationId)
      const title =
        frame.title || relatedShot?.camera || relatedShot?.description || scene?.title || ""
      const description =
        frame.description || relatedShot?.action || relatedShot?.description || t("frameNumber")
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

    setFrames(nextFrames)
    setSelectedFrameId((prev) =>
      prev && nextFrames.some((item) => item.id === prev) ? prev : (nextFrames[0]?.id ?? null),
    )
  }, [framesQuery.data, scene?.shots, scene?.title, sceneGenerations, t])

  const selectedFrame = frames.find((frame) => frame.id === selectedFrameId) ?? frames[0] ?? null

  const sensors = useSensors(
    useSensor(PointerSensor, {
      activationConstraint: { distance: 6 },
    }),
    useSensor(KeyboardSensor, { coordinateGetter: sortableKeyboardCoordinates }),
  )

  const reorderMutation = useMutation({
    mutationFn: async (frameIds: string[]) => {
      if (!clients || !sceneId) throw new Error("API client is not ready")
      return reorderFrames(clients, { sceneId, frameIds })
    },
    onSuccess: (updated) => {
      queryClient.setQueryData(["storyboard-frames", sceneId], updated)
      toast.success(t("framesReordered"))
    },
    onError: () => {
      toast.error(t("framesReorderFailed"))
    },
  })

  const handleDragEnd = (event: DragEndEvent) => {
    const { active, over } = event
    if (!over || active.id === over.id) return
    setFrames((prev) => {
      const oldIndex = prev.findIndex((frame) => frame.id === active.id)
      const newIndex = prev.findIndex((frame) => frame.id === over.id)
      if (oldIndex === -1 || newIndex === -1) return prev
      const previousOrder = prev.slice()
      const reordered = arrayMove(prev, oldIndex, newIndex).map((frame, index) => ({
        ...frame,
        frameNumber: index + 1,
      }))
      reorderMutation.mutate(
        reordered.map((frame) => frame.id),
        {
          onError: () => {
            setFrames(previousOrder)
          },
        },
      )
      return reordered
    })
  }

  const handleSelectFrame = (frameId: string) => {
    setSelectedFrameId(frameId)
  }

  const handleEditFrame = (generation?: UiGeneration) => {
    if (!generation) {
      toast.info(t("noStoryboardsYet"))
      return
    }
    navigate(`/editor/${generation.id}`)
  }

  const handleAnimateFrame = (generation?: UiGeneration) => {
    if (!generation) {
      toast.info(t("noStoryboardsYet"))
      return
    }
    navigate(`/animator/${generation.id}`)
  }

  const deleteFrameMutation = useMutation({
    mutationFn: async (record: FrameRecord) => {
      if (!clients) throw new Error("API client is not ready")
      const metadata = { ...record.frame.metadata, deleted: true }
      await clients.task.updateFrameMeta({
        frameId: record.id,
        frame: {
          generationId: record.frame.generationId,
          title: record.frame.title,
          description: record.frame.description,
          notes: record.frame.notes,
          imageUrl: record.frame.imageUrl,
          previousImageUrl: record.frame.previousImageUrl,
          author: record.frame.author,
          metadata: JSON.stringify(metadata),
        },
      })
      return record.id
    },
    onSuccess: (removedId) => {
      setFrames((prev) => prev.filter((frame) => frame.id !== removedId))
      setSelectedFrameId((prev) => (prev === removedId ? null : prev))
      toast.success(t("frameDeleted"))
      queryClient.invalidateQueries({ queryKey: ["storyboard-frames", sceneId] })
    },
    onError: () => {
      toast.error(t("frameDeleteFailed"))
    },
  })

  const handleDeleteFrame = (frameId: string) => {
    const target = frames.find((frame) => frame.id === frameId)
    if (!target) return
    deleteFrameMutation.mutate(target)
  }

  const historyItems = useMemo(() => {
    if (sceneGenerations.length === 0) return []
    return sceneGenerations
      .slice()
      .reverse()
      .map((generation, index) => ({
        id: generation.id,
        label: t(qualityLabelKey[generation.quality] ?? "qualityUnset"),
        generation,
        index,
      }))
  }, [sceneGenerations, t])

  if (!clients) {
    return (
      <div className="min-h-screen bg-background">
        <Header />
        <main className="flex min-h-[70vh] items-center justify-center px-6 text-sm text-muted-foreground">
          {t("apiConnecting")}
        </main>
      </div>
    )
  }

  if (sceneQuery.isLoading) {
    return (
      <div className="min-h-screen bg-background">
        <Header />
        <main className="flex min-h-[70vh] items-center justify-center px-6 text-sm text-muted-foreground">
          {t("loading")}
        </main>
      </div>
    )
  }

  if (!scene) {
    return (
      <div className="min-h-screen bg-background">
        <Header />
        <main className="flex min-h-[70vh] items-center justify-center px-6 text-center text-sm text-muted-foreground">
          {t("sceneNotFound")}
        </main>
      </div>
    )
  }

  return (
    <div className="relative min-h-screen bg-background">
      <Header />
      <main className="container relative mx-auto px-6 pt-24 pb-16">
        <div className="mb-6 flex flex-wrap items-center justify-between gap-3">
          <button
            type="button"
            onClick={() => navigate(-1)}
            className="inline-flex items-center gap-2 text-sm text-muted-foreground transition hover:text-foreground"
          >
            <ArrowLeft className="h-4 w-4" strokeWidth={2} />
            {t("backToProjects")}
          </button>
          <ToggleGroup
            type="single"
            value={viewMode}
            onValueChange={(value) => value && setViewMode(value as ViewMode)}
            className="rounded-full border border-border/60 bg-white p-1 text-xs font-medium"
          >
            <ToggleGroupItem
              value="visual"
              className="inline-flex items-center gap-2 rounded-full px-4 py-1"
            >
              <Film className="h-3.5 w-3.5" strokeWidth={2} />
              {t("storyboardViewVisual")}
            </ToggleGroupItem>
            <ToggleGroupItem
              value="list"
              className="inline-flex items-center gap-2 rounded-full px-4 py-1"
            >
              <CircleDashed className="h-3.5 w-3.5" strokeWidth={2} />
              {t("storyboardViewList")}
            </ToggleGroupItem>
          </ToggleGroup>
        </div>

        <section className="space-y-6">
          <div className="space-y-1">
            <h1 className="text-2xl font-semibold tracking-tight">{scene.title}</h1>
            <p className="text-sm text-muted-foreground">{t("storyboardSubtitle")}</p>
          </div>

          <div className="grid gap-6 lg:grid-cols-[minmax(0,1fr),340px]">
            <div className="rounded-3xl border border-border/60 bg-white/90 p-6 shadow-lg shadow-primary/5">
              <div className="flex items-center justify-between">
                <span className="text-sm font-semibold uppercase tracking-[0.3em] text-muted-foreground">
                  {t("storyboardFramesHeading")}
                </span>
                <span className="text-xs text-muted-foreground">
                  {frames.length} {t("frames")}
                </span>
              </div>

              <DndContext
                sensors={sensors}
                collisionDetection={closestCenter}
                onDragEnd={handleDragEnd}
              >
                <SortableContext items={frames.map((frame) => frame.id)}>
                  {viewMode === "visual" ? (
                    <div className="mt-4 grid gap-4 md:grid-cols-2 xl:grid-cols-3">
                      {frames.map((frame) => (
                        <StoryboardVisualCard
                          key={frame.id}
                          frame={{
                            id: frame.id,
                            imageUrl: frame.imageUrl,
                            frameNumber: frame.frameNumber,
                            title: frame.title,
                            description: frame.description,
                            notes: frame.notes,
                          }}
                          index={frame.frameNumber - 1}
                          isSelected={frame.id === selectedFrameId}
                          onSelect={handleSelectFrame}
                        />
                      ))}
                    </div>
                  ) : (
                    <div className="mt-4 space-y-2">
                      {frames.map((frame, index) => (
                        <StoryboardListItem
                          key={frame.id}
                          frame={{
                            id: frame.id,
                            imageUrl: frame.imageUrl,
                            frameNumber: frame.frameNumber,
                            title: frame.title,
                            description: frame.description,
                            notes: frame.notes,
                          }}
                          index={index}
                          isSelected={frame.id === selectedFrameId}
                          onSelect={handleSelectFrame}
                          onEdit={() => handleEditFrame(frame.generation)}
                          onDelete={() => handleDeleteFrame(frame.id)}
                        />
                      ))}
                    </div>
                  )}
                </SortableContext>
              </DndContext>
            </div>

            <div className="space-y-6">
              <div className="rounded-3xl border border-border/60 bg-white/90 p-5 shadow-lg shadow-primary/5">
                <div className="flex items-center gap-2">
                  <ChevronRight className="h-4 w-4 text-muted-foreground" strokeWidth={2} />
                  <span className="text-sm font-semibold uppercase tracking-[0.3em] text-muted-foreground">
                    {t("storyboardSelectionTitle")}
                  </span>
                </div>
                {selectedFrame ? (
                  <div className="mt-4 space-y-4 text-sm">
                    <div>
                      <p className="text-xs uppercase tracking-[0.3em] text-muted-foreground">
                        {t("frameNumber")} #{selectedFrame.frameNumber}
                      </p>
                      <p className="text-lg font-semibold text-foreground">{selectedFrame.title}</p>
                    </div>
                    <div className="space-y-1 text-muted-foreground">
                      <p>{selectedFrame.description}</p>
                      {selectedFrame.notes && <p className="text-xs">{selectedFrame.notes}</p>}
                    </div>
                    <div className="grid gap-2">
                      <Button
                        type="button"
                        onClick={() => handleEditFrame(selectedFrame.generation)}
                        className="inline-flex items-center justify-center gap-2"
                      >
                        <ClipboardEdit className="h-4 w-4" strokeWidth={2} />
                        {t("openEditor")}
                      </Button>
                      <Button
                        type="button"
                        variant="outline"
                        onClick={() => handleAnimateFrame(selectedFrame.generation)}
                        className="inline-flex items-center justify-center gap-2"
                      >
                        <PlayCircle className="h-4 w-4" strokeWidth={2} />
                        {t("openAnimator")}
                      </Button>
                      <Button
                        type="button"
                        variant="ghost"
                        className="inline-flex items-center justify-center gap-2 text-red-600 hover:text-red-700"
                        disabled={deleteFrameMutation.isPending}
                        onClick={() => handleDeleteFrame(selectedFrame.id)}
                      >
                        <CircleDashed className="h-4 w-4" strokeWidth={2} />
                        {t("deleteFrame")}
                      </Button>
                    </div>
                  </div>
                ) : (
                  <p className="mt-4 text-sm text-muted-foreground">{t("noShotsYet")}</p>
                )}
              </div>

              <div className="rounded-3xl border border-border/60 bg-white/90 p-5 shadow-lg shadow-primary/5">
                <div className="flex items-center gap-2">
                  <History className="h-4 w-4 text-muted-foreground" strokeWidth={2} />
                  <span className="text-sm font-semibold uppercase tracking-[0.3em] text-muted-foreground">
                    {t("storyboardHistoryTitle")}
                  </span>
                </div>
                {historyItems.length > 0 ? (
                  <ol className="mt-4 space-y-3 text-sm">
                    {historyItems.map((entry) => (
                      <li
                        key={entry.id}
                        className="flex items-center justify-between rounded-2xl border border-border/60 bg-white/95 px-3 py-2"
                      >
                        <div className="flex flex-col">
                          <span className="font-semibold text-foreground">{entry.label}</span>
                          <span className="text-xs text-muted-foreground">
                            #{entry.generation?.id.slice(-4)}
                          </span>
                        </div>
                        <Button
                          type="button"
                          variant="ghost"
                          className="inline-flex items-center gap-1 text-primary"
                          onClick={() => handleEditFrame(entry.generation)}
                        >
                          <CircleCheck className="h-3.5 w-3.5" strokeWidth={2} />
                          {t("historyOpen")}
                        </Button>
                      </li>
                    ))}
                  </ol>
                ) : (
                  <p className="mt-4 text-sm text-muted-foreground">{t("historyEmpty")}</p>
                )}
              </div>
            </div>
          </div>
        </section>
      </main>
    </div>
  )
}

export default Storyboard
