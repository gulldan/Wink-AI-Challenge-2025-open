import { useEffect, useMemo, useState } from "react"
import {
  Dialog,
  DialogContent,
  DialogFooter,
  DialogHeader,
  DialogTitle,
} from "@/components/ui/dialog"
import { Button } from "@/components/ui/button"
import { Input } from "@/components/ui/input"
import { Label } from "@/components/ui/label"
import { Badge } from "@/components/ui/badge"
import { Loader2, X } from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"
import type { SceneEntities } from "@/types/entities"

interface SceneEntitiesDialogProps {
  open: boolean
  entities: SceneEntities | null
  onClose: () => void
  onSave: (data: SceneEntities) => void
  isSaving?: boolean
}

type ListField = "characters" | "locations" | "props"

const emptyEntities: SceneEntities = {
  characters: [],
  locations: [],
  props: [],
  tone: "",
  visualStyle: "",
  timeOfDay: "",
}

export const SceneEntitiesDialog = ({
  open,
  entities,
  onClose,
  onSave,
  isSaving = false,
}: SceneEntitiesDialogProps) => {
  const initialState = useMemo(() => entities ?? emptyEntities, [entities])
  const [formState, setFormState] = useState<SceneEntities>(initialState)
  const [pendingAdd, setPendingAdd] = useState<Record<ListField, string>>({
    characters: "",
    locations: "",
    props: "",
  })
  const { t } = useLanguage()

  useEffect(() => {
    setFormState(initialState)
    setPendingAdd({ characters: "", locations: "", props: "" })
  }, [initialState])

  const handleAdd = (field: ListField) => {
    const value = pendingAdd[field].trim()
    if (!value) return
    setFormState((prev) => ({ ...prev, [field]: [...prev[field], value] }))
    setPendingAdd((prev) => ({ ...prev, [field]: "" }))
  }

  const handleRemove = (field: ListField, value: string) => {
    setFormState((prev) => ({ ...prev, [field]: prev[field].filter((item) => item !== value) }))
  }

  const handleListKeyDown = (event: React.KeyboardEvent<HTMLInputElement>, field: ListField) => {
    if (event.key === "Enter") {
      event.preventDefault()
      handleAdd(field)
    }
  }

  const handleSave = () => {
    onSave(formState)
  }

  const updateField = (field: keyof SceneEntities, value: string) => {
    setFormState((prev) => ({ ...prev, [field]: value }))
  }

  return (
    <Dialog
      open={open}
      onOpenChange={(next) => {
        if (!next) onClose()
      }}
    >
      <DialogContent className="max-w-2xl">
        <DialogHeader>
          <DialogTitle className="text-lg font-semibold">{t("entitiesModalTitle")}</DialogTitle>
          <p className="text-sm text-muted-foreground">{t("entitiesModalSubtitle")}</p>
        </DialogHeader>

        <div className="space-y-6">
          {(["characters", "locations", "props"] as ListField[]).map((field) => (
            <div key={field} className="space-y-2">
              <Label htmlFor={`entities-${field}`} className="text-sm font-medium">
                {t(
                  field === "characters"
                    ? "entityCharacters"
                    : field === "locations"
                      ? "entityLocations"
                      : "entityProps",
                )}
              </Label>
              <div className="flex flex-wrap gap-2">
                {formState[field].length > 0 ? (
                  formState[field].map((item) => (
                    <Badge key={item} variant="secondary" className="flex items-center gap-1">
                      {item}
                      <button
                        type="button"
                        aria-label={t("removeItem") ?? "Remove"}
                        className="inline-flex h-4 w-4 items-center justify-center rounded-full bg-muted text-muted-foreground"
                        onClick={() => handleRemove(field, item)}
                      >
                        <X className="h-3 w-3" />
                      </button>
                    </Badge>
                  ))
                ) : (
                  <span className="text-xs text-muted-foreground">{t("entitiesEmpty")}</span>
                )}
              </div>
              <div className="flex gap-2">
                <Input
                  id={`entities-${field}`}
                  value={pendingAdd[field]}
                  onChange={(event) =>
                    setPendingAdd((prev) => ({ ...prev, [field]: event.target.value }))
                  }
                  onKeyDown={(event) => handleListKeyDown(event, field)}
                  placeholder={t("addEntityPlaceholder") ?? "Добавить"}
                />
                <Button type="button" onClick={() => handleAdd(field)}>
                  {t("add") ?? "Add"}
                </Button>
              </div>
            </div>
          ))}

          <div className="grid gap-4 md:grid-cols-3">
            <div className="space-y-2">
              <Label htmlFor="entity-tone">{t("entityTone")}</Label>
              <Input
                id="entity-tone"
                value={formState.tone}
                onChange={(event) => updateField("tone", event.target.value)}
                placeholder={t("tonePlaceholder") ?? "Нейтрально"}
              />
            </div>
            <div className="space-y-2">
              <Label htmlFor="entity-visual-style">{t("entityVisualStyle")}</Label>
              <Input
                id="entity-visual-style"
                value={formState.visualStyle}
                onChange={(event) => updateField("visualStyle", event.target.value)}
                placeholder={t("visualPlaceholder") ?? "Кинематографично"}
              />
            </div>
            <div className="space-y-2">
              <Label htmlFor="entity-time-of-day">{t("entityTimeOfDay")}</Label>
              <Input
                id="entity-time-of-day"
                value={formState.timeOfDay}
                onChange={(event) => updateField("timeOfDay", event.target.value)}
                placeholder={t("timePlaceholder") ?? "День"}
              />
            </div>
          </div>

          <div className="space-y-1">
            <Label className="text-sm font-medium">{t("manualEntitiesNotice")}</Label>
            <p className="text-xs text-muted-foreground">{t("entitiesPersistInfo")}</p>
          </div>
        </div>

        <DialogFooter className="flex flex-col gap-3 sm:flex-row sm:justify-end">
          <div className="flex gap-2">
            <Button type="button" variant="outline" onClick={onClose}>
              {t("cancel")}
            </Button>
            <Button type="button" onClick={handleSave} disabled={isSaving}>
              {isSaving ? <Loader2 className="mr-2 h-4 w-4 animate-spin" /> : null}
              {t("saveChanges")}
            </Button>
          </div>
        </DialogFooter>
      </DialogContent>
    </Dialog>
  )
}
