import { useState } from "react"
import { MoreHorizontal, Trash2, Copy, ShieldAlert } from "lucide-react"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import {
  AlertDialog,
  AlertDialogAction,
  AlertDialogCancel,
  AlertDialogContent,
  AlertDialogDescription,
  AlertDialogFooter,
  AlertDialogHeader,
  AlertDialogTitle,
} from "@/components/ui/alert-dialog"
import { Button } from "@/components/ui/button"
import { useLanguage } from "@/contexts/LanguageContext"
import type { UiTask } from "@/api/transformers"
import { toast } from "sonner"

export interface ProjectActionsMenuProps {
  project: Pick<UiTask, "id" | "filename">
  onDelete: (taskId: string) => Promise<void> | void
  duplicateWarning?: string | null
}

export const ProjectActionsMenu = ({
  project,
  onDelete,
  duplicateWarning,
}: ProjectActionsMenuProps) => {
  const { t } = useLanguage()
  const [isAlertOpen, setIsAlertOpen] = useState(false)
  const [isDeleting, setIsDeleting] = useState(false)

  const handleDelete = async () => {
    try {
      setIsDeleting(true)
      await onDelete(project.id)
      toast.success(t("projectDeleted"))
    } catch (error) {
      console.error(error)
      toast.error(t("projectDeleteFailed"))
    } finally {
      setIsDeleting(false)
      setIsAlertOpen(false)
    }
  }

  return (
    <>
      <DropdownMenu>
        <DropdownMenuTrigger asChild>
          <Button
            variant="ghost"
            size="icon"
            className="rounded-full"
            onClick={(event) => event.stopPropagation()}
            onKeyDown={(event) => event.stopPropagation()}
          >
            <MoreHorizontal className="h-4 w-4" />
            <span className="sr-only">{t("openMenu")}</span>
          </Button>
        </DropdownMenuTrigger>
        <DropdownMenuContent align="end" className="w-52">
          {duplicateWarning && (
            <DropdownMenuItem asChild>
              <div className="cursor-default items-start gap-2">
                <ShieldAlert className="mt-0.5 h-4 w-4 text-amber-500" />
                <div className="text-xs leading-snug text-muted-foreground">{duplicateWarning}</div>
              </div>
            </DropdownMenuItem>
          )}
          <DropdownMenuItem
            onClick={(e) => {
              e.stopPropagation()
              navigator.clipboard
                .writeText(project.id)
                .then(() => toast.success(t("copiedTaskId")))
                .catch(() => toast.error(t("copyFailed")))
            }}
          >
            <Copy className="mr-2 h-4 w-4" />
            {t("copyTaskId")}
          </DropdownMenuItem>
          <DropdownMenuItem
            onClick={(e) => {
              e.stopPropagation()
              setIsAlertOpen(true)
            }}
            className="text-red-600 focus:text-red-600"
          >
            <Trash2 className="mr-2 h-4 w-4" />
            {t("deleteProject")}
          </DropdownMenuItem>
        </DropdownMenuContent>
      </DropdownMenu>

      <AlertDialog open={isAlertOpen} onOpenChange={setIsAlertOpen}>
        <AlertDialogContent onClick={(e) => e.stopPropagation()}>
          <AlertDialogHeader>
            <AlertDialogTitle>{t("deleteProjectTitle")}</AlertDialogTitle>
            <AlertDialogDescription>
              {t("deleteProjectDescription")} <strong>{project.filename}</strong>
            </AlertDialogDescription>
          </AlertDialogHeader>
          <AlertDialogFooter>
            <AlertDialogCancel disabled={isDeleting} onClick={(e) => e.stopPropagation()}>
              {t("cancel")}
            </AlertDialogCancel>
            <AlertDialogAction
              onClick={(e) => {
                e.stopPropagation()
                handleDelete()
              }}
              disabled={isDeleting}
              className="bg-red-600 text-red-50 hover:bg-red-600/90"
            >
              {isDeleting ? t("deleting") : t("deleteProjectConfirm")}
            </AlertDialogAction>
          </AlertDialogFooter>
        </AlertDialogContent>
      </AlertDialog>
    </>
  )
}
