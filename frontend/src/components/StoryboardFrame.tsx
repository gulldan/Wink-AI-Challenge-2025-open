import { motion } from "framer-motion"
import { Edit2, Trash2, GripVertical } from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"
import { useSortable } from "@dnd-kit/sortable"

interface StoryboardFrameProps {
  frame: {
    id: string
    imageUrl: string
    frameNumber: number
    cameraAngle: string
    action: string
    notes?: string
  }
  onEdit: (id: string) => void
  onDelete: (id: string) => void
  index: number
}

export const StoryboardFrame = ({ frame, onEdit, onDelete, index }: StoryboardFrameProps) => {
  const { t } = useLanguage()

  const { attributes, listeners, setNodeRef, transform, transition, isDragging } = useSortable({
    id: frame.id,
  })

  const style: React.CSSProperties = {
    transform: transform ? `translate3d(${transform.x}px, ${transform.y}px, 0)` : undefined,
    transition,
  }

  return (
    <motion.div
      ref={setNodeRef}
      style={style}
      initial={{ opacity: 0, y: 20 }}
      animate={{ opacity: 1, y: 0 }}
      transition={{ delay: index * 0.1, duration: 0.4 }}
      className={`group relative flex h-full flex-col overflow-hidden rounded-2xl border-2 bg-white/50 backdrop-blur-xl transition-all duration-300 ${
        isDragging
          ? "border-primary/50 opacity-50 scale-105 shadow-2xl rotate-2"
          : "border-border/40 hover:border-primary/30 hover:shadow-xl"
      }`}
    >
      {/* Draggable Area - Full Card except buttons */}
      <div
        {...attributes}
        {...listeners}
        className="flex flex-1 flex-col cursor-grab active:cursor-grabbing touch-none"
      >
        {/* Frame Image */}
        <div className="relative aspect-video overflow-hidden bg-muted">
          <img
            src={frame.imageUrl}
            alt={`${t("frameNumber")} ${frame.frameNumber}`}
            className="h-full w-full object-cover transition-transform duration-300 group-hover:scale-105"
          />
          <div className="absolute left-3 top-3 rounded-lg bg-black/60 px-3 py-1.5 text-sm font-semibold text-white backdrop-blur-sm">
            {t("frameNumber")} {frame.frameNumber}
          </div>
          {/* Drag Indicator */}
          <div className="absolute right-3 top-3 flex items-center gap-1.5 rounded-lg bg-black/60 px-2 py-1.5 opacity-0 backdrop-blur-sm transition-opacity group-hover:opacity-100">
            <GripVertical className="h-4 w-4 text-white" strokeWidth={2} />
            <span className="text-xs font-medium text-white">Перетащите</span>
          </div>
        </div>

        {/* Frame Details */}
        <div className="flex flex-1 flex-col p-4">
          <div className="flex-1 space-y-3">
            <div>
              <div className="text-xs font-medium text-muted-foreground mb-1">
                {t("cameraAngle")}
              </div>
              <div className="text-sm font-medium">{frame.cameraAngle}</div>
            </div>

            <div>
              <div className="text-xs font-medium text-muted-foreground mb-1">{t("action")}</div>
              <div className="text-sm leading-relaxed">{frame.action}</div>
            </div>

            {frame.notes && (
              <div>
                <div className="text-xs font-medium text-muted-foreground mb-1">{t("notes")}</div>
                <div className="text-sm text-muted-foreground leading-relaxed">{frame.notes}</div>
              </div>
            )}
          </div>
        </div>
      </div>

      {/* Actions - Outside draggable area */}
      <div className="grid grid-cols-2 gap-3 p-4 pt-0">
        <button
          type="button"
          onClick={(e) => {
            e.stopPropagation()
            onEdit(frame.id)
          }}
          className="flex h-11 items-center justify-center rounded-xl border-2 border-gray-300 bg-gray-100/80 text-gray-900 backdrop-blur-xl transition-all hover:border-gray-400 hover:bg-gray-200"
        >
          <Edit2 className="h-4 w-4" strokeWidth={2.5} />
        </button>
        <button
          type="button"
          onClick={(e) => {
            e.stopPropagation()
            onDelete(frame.id)
          }}
          className="flex h-11 items-center justify-center rounded-xl border-2 border-red-200 bg-red-50/80 text-red-700 backdrop-blur-xl transition-all hover:border-red-300 hover:bg-red-100"
        >
          <Trash2 className="h-4 w-4" strokeWidth={2.5} />
        </button>
      </div>
    </motion.div>
  )
}
