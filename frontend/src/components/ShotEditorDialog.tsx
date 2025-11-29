import { useEffect, useMemo, useState, type KeyboardEvent } from "react"
import { Dialog, DialogFooter, DialogHeader, DialogTitle } from "@/components/ui/dialog"
import { ResponsiveDialogContent } from "@/components/ui/responsive-dialog"
import { Button } from "@/components/ui/button"
import { Input } from "@/components/ui/input"
import { Label } from "@/components/ui/label"
import { Textarea } from "@/components/ui/textarea"
import { Switch } from "@/components/ui/switch"
import { Badge } from "@/components/ui/badge"
import { Loader2, Plus, X } from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"
import type { UiShot } from "@/api/transformers"

export type ShotEditorForm = {
  description: string
  camera: string
  action: string
  notes: string
  characters: string[]
  locations: string[]
  props: string[]
  tone: string
  visualStyle: string
  timeOfDay: string
  shotDuration: number
  persistEntities: boolean
  insertAfterId: string | null
}

type ListField = "characters" | "locations" | "props"

interface ShotEditorDialogProps {
  open: boolean
  mode: "create" | "edit"
  shot: UiShot | null
  shots: UiShot[]
  insertAfterId: string | null
  onClose: () => void
  onSubmit: (data: ShotEditorForm) => void
  isSubmitting?: boolean
}

const emptyForm: ShotEditorForm = {
  description: "",
  camera: "",
  action: "",
  notes: "",
  characters: [],
  locations: [],
  props: [],
  tone: "",
  visualStyle: "",
  timeOfDay: "",
  shotDuration: 8,
  persistEntities: true,
  insertAfterId: null,
}

export const ShotEditorDialog = ({
  open,
  mode,
  shot,
  shots,
  insertAfterId,
  onClose,
  onSubmit,
  isSubmitting = false,
}: ShotEditorDialogProps) => {
  const { t } = useLanguage()
  const initialState = useMemo<ShotEditorForm>(() => {
    if (shot) {
      return {
        description: shot.description ?? "",
        camera: shot.camera ?? "",
        action: shot.action ?? "",
        notes: shot.notes ?? "",
        characters: shot.characters ?? [],
        locations: shot.locations ?? [],
        props: shot.props ?? [],
        tone: shot.tone ?? "",
        visualStyle: shot.visualStyle ?? "",
        timeOfDay: shot.timeOfDay ?? "",
        shotDuration: Number.isFinite(shot.shotDuration) ? shot.shotDuration : 8,
        persistEntities: true,
        insertAfterId,
      }
    }
    return {
      ...emptyForm,
      insertAfterId,
    }
  }, [shot, insertAfterId])

  const [formState, setFormState] = useState<ShotEditorForm>(initialState)
  const [pendingAdd, setPendingAdd] = useState<Record<ListField, string>>({
    characters: "",
    locations: "",
    props: "",
  })

  useEffect(() => {
    setFormState(initialState)
    setPendingAdd({ characters: "", locations: "", props: "" })
  }, [initialState])

  const updateField = (field: keyof ShotEditorForm, value: string | number | boolean) => {
    setFormState((prev) => ({ ...prev, [field]: value }) as ShotEditorForm)
  }

  const handleListAdd = (field: ListField) => {
    const value = pendingAdd[field].trim()
    if (!value) return
    setFormState((prev) => ({
      ...prev,
      [field]: prev[field].includes(value) ? prev[field] : [...prev[field], value],
    }))
    setPendingAdd((prev) => ({ ...prev, [field]: "" }))
  }

  const handleListRemove = (field: ListField, value: string) => {
    setFormState((prev) => ({
      ...prev,
      [field]: prev[field].filter((item) => item !== value),
    }))
  }

  const handleListKeyDown = (event: KeyboardEvent<HTMLInputElement>, field: ListField) => {
    if (event.key === "Enter") {
      event.preventDefault()
      handleListAdd(field)
    }
  }

  const handleSubmit = () => {
    onSubmit(formState)
  }

  const shotOptions = useMemo(() => {
    return shots.map((item, index) => ({
      id: item.id,
      label: `${t("shotLabel")} #${index + 1}`,
    }))
  }, [shots, t])

  return (
    <Dialog
      open={open}
      onOpenChange={(next) => {
        if (!next) onClose()
      }}
    >
      <ResponsiveDialogContent className="h-full">
        <div className="flex h-full flex-col">
          <div className="border-b border-border/60 bg-background/95 px-6 py-4">
            <DialogHeader className="space-y-2 text-left">
              <DialogTitle className="text-xl font-semibold">
                {mode === "create" ? t("shotEditorCreateTitle") : t("shotEditorEditTitle")}
              </DialogTitle>
              <p className="text-sm text-muted-foreground">{t("shotEditorSubtitle")}</p>
            </DialogHeader>
          </div>

          <div className="flex-1 overflow-y-auto px-6 py-6">
            <div className="space-y-6">
              {mode === "create" && (
                <section className="space-y-2 rounded-2xl border border-border/60 bg-white/80 px-4 py-3">
                  <Label
                    htmlFor="shot-insert-after"
                    className="text-sm font-medium text-foreground"
                  >
                    {t("shotEditorInsertLabel")}
                  </Label>
                  <select
                    id="shot-insert-after"
                    className="w-full rounded-xl border border-border/60 px-3 py-2 text-sm"
                    value={formState.insertAfterId ?? "__start"}
                    onChange={(event) => {
                      updateField(
                        "insertAfterId",
                        event.target.value === "__start" ? null : event.target.value,
                      )
                    }}
                  >
                    <option value="__start">{t("shotEditorInsertBeginning")}</option>
                    {shotOptions.map((option) => (
                      <option key={option.id} value={option.id}>
                        {t("shotEditorInsertAfter").replace("{{label}}", option.label)}
                      </option>
                    ))}
                  </select>
                  <p className="text-xs text-muted-foreground">{t("shotEditorInsertHint")}</p>
                </section>
              )}

              <section className="space-y-4 rounded-2xl border border-border/60 bg-white/80 px-4 py-4">
                <div className="grid gap-4 xl:grid-cols-2">
                  <div className="space-y-2">
                    <Label htmlFor="shot-description">{t("shotEditorDescription")}</Label>
                    <Textarea
                      id="shot-description"
                      value={formState.description}
                      onChange={(event) => updateField("description", event.target.value)}
                      placeholder={t("shotEditorDescriptionPlaceholder")}
                      className="min-h-[140px] resize-none"
                    />
                  </div>
                  <div className="space-y-2">
                    <Label htmlFor="shot-action">{t("shotEditorAction")}</Label>
                    <Textarea
                      id="shot-action"
                      value={formState.action}
                      onChange={(event) => updateField("action", event.target.value)}
                      placeholder={t("shotEditorActionPlaceholder")}
                      className="min-h-[140px] resize-none"
                    />
                  </div>
                </div>
                <div className="grid gap-4 xl:grid-cols-2">
                  <div className="space-y-2">
                    <Label htmlFor="shot-camera">{t("shotEditorCamera")}</Label>
                    <Input
                      id="shot-camera"
                      value={formState.camera}
                      onChange={(event) => updateField("camera", event.target.value)}
                      placeholder={t("shotEditorCameraPlaceholder")}
                    />
                  </div>
                  <div className="space-y-2">
                    <Label htmlFor="shot-notes">{t("shotEditorNotes")}</Label>
                    <Textarea
                      id="shot-notes"
                      value={formState.notes}
                      onChange={(event) => updateField("notes", event.target.value)}
                      placeholder={t("shotEditorNotesPlaceholder")}
                      rows={3}
                    />
                  </div>
                </div>
                <div className="grid gap-4 xl:grid-cols-3">
                  <div className="space-y-2">
                    <Label htmlFor="shot-tone">{t("entityTone")}</Label>
                    <Input
                      id="shot-tone"
                      value={formState.tone}
                      onChange={(event) => updateField("tone", event.target.value)}
                      placeholder={t("tonePlaceholder") ?? "Напряжённый вечер"}
                    />
                  </div>
                  <div className="space-y-2">
                    <Label htmlFor="shot-style">{t("entityVisualStyle")}</Label>
                    <Input
                      id="shot-style"
                      value={formState.visualStyle}
                      onChange={(event) => updateField("visualStyle", event.target.value)}
                      placeholder={t("visualPlaceholder") ?? "Кинематографично"}
                    />
                  </div>
                  <div className="space-y-2">
                    <Label htmlFor="shot-time">{t("entityTimeOfDay")}</Label>
                    <Input
                      id="shot-time"
                      value={formState.timeOfDay}
                      onChange={(event) => updateField("timeOfDay", event.target.value)}
                      placeholder={t("timePlaceholder") ?? "Рассвет"}
                    />
                  </div>
                </div>
                <div className="grid gap-4 xl:grid-cols-2">
                  <div className="space-y-2">
                    <Label htmlFor="shot-duration">{t("shotDurationLabel")}</Label>
                    <Input
                      id="shot-duration"
                      type="number"
                      min={1}
                      value={formState.shotDuration}
                      onChange={(event) =>
                        updateField("shotDuration", Number.parseInt(event.target.value, 10) || 0)
                      }
                      placeholder={t("shotDurationPlaceholder")}
                    />
                  </div>
                  <div className="flex flex-col justify-end rounded-2xl border border-border/60 px-4 py-3">
                    <Label htmlFor="shot-persist" className="text-sm font-semibold text-foreground">
                      {t("shotEditorPersistTitle")}
                    </Label>
                    <p className="text-xs text-muted-foreground">{t("shotEditorPersistHint")}</p>
                    <div className="mt-3">
                      <Switch
                        id="shot-persist"
                        checked={formState.persistEntities}
                        onCheckedChange={(checked) => updateField("persistEntities", checked)}
                      />
                    </div>
                  </div>
                </div>
              </section>

              <section className="rounded-2xl border border-border/60 bg-white/80 px-4 py-4">
                <div className="grid gap-5 lg:grid-cols-2 xl:grid-cols-3">
                  {(["characters", "locations", "props"] as ListField[]).map((field) => (
                    <div key={field} className="space-y-3 rounded-2xl border border-border/40 p-3">
                      <div className="flex items-center justify-between">
                        <Label className="text-sm font-medium text-foreground">
                          {field === "characters"
                            ? t("entityCharacters")
                            : field === "locations"
                              ? t("entityLocations")
                              : t("entityProps")}
                        </Label>
                        <span className="text-xs text-muted-foreground">
                          {t("shotEditorListHint")?.replace(
                            "{{count}}",
                            String(formState[field].length),
                          )}
                        </span>
                      </div>
                      <div className="flex flex-wrap gap-2">
                        {formState[field].length === 0 ? (
                          <span className="text-xs text-muted-foreground">
                            {t("entitiesEmpty")}
                          </span>
                        ) : (
                          formState[field].map((item) => (
                            <Badge
                              key={item}
                              variant="secondary"
                              className="flex items-center gap-1"
                            >
                              {item}
                              <button
                                type="button"
                                aria-label={t("removeItem") ?? "Remove"}
                                className="inline-flex h-4 w-4 items-center justify-center rounded-full bg-muted text-muted-foreground"
                                onClick={() => handleListRemove(field, item)}
                              >
                                <X className="h-3 w-3" />
                              </button>
                            </Badge>
                          ))
                        )}
                      </div>
                      <div className="flex gap-2">
                        <Input
                          value={pendingAdd[field]}
                          onChange={(event) =>
                            setPendingAdd((prev) => ({ ...prev, [field]: event.target.value }))
                          }
                          onKeyDown={(event) => handleListKeyDown(event, field)}
                          placeholder={t("addEntityPlaceholder") ?? "Добавить"}
                        />
                        <Button
                          type="button"
                          variant="outline"
                          onClick={() => handleListAdd(field)}
                        >
                          <Plus className="mr-1 h-4 w-4" strokeWidth={2} />
                          {t("add") ?? "Add"}
                        </Button>
                      </div>
                    </div>
                  ))}
                </div>
              </section>
            </div>
          </div>

          <div className="border-t border-border/60 bg-background/95 px-6 py-4">
            <DialogFooter className="gap-3 sm:flex-row sm:justify-end">
              <Button variant="outline" onClick={onClose}>
                {t("cancel")}
              </Button>
              <Button onClick={handleSubmit} disabled={isSubmitting}>
                {isSubmitting && <Loader2 className="mr-2 h-4 w-4 animate-spin" />}
                {mode === "create" ? t("shotEditorCreateCta") : t("shotEditorSaveCta")}
              </Button>
            </DialogFooter>
          </div>
        </div>
      </ResponsiveDialogContent>
    </Dialog>
  )
}

export default ShotEditorDialog
