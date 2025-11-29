import { motion } from "framer-motion"
import { GripVertical } from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"
import { useSortable } from "@dnd-kit/sortable"

interface StoryboardVisualCardProps {
  frame: {
    id: string
    imageUrl: string
    frameNumber: number
    title: string
    description: string
    notes?: string
  }
  index: number
  isSelected?: boolean
  onSelect?: (id: string) => void
}

export const StoryboardVisualCard = ({
  frame,
  index,
  isSelected = false,
  onSelect,
}: StoryboardVisualCardProps) => {
  const { t } = useLanguage()

  const { attributes, listeners, setNodeRef, transform, transition, isDragging } = useSortable({
    id: frame.id,
  })

  const style: React.CSSProperties = {
    transform: transform ? `translate3d(${transform.x}px, ${transform.y}px, 0)` : undefined,
    transition,
  }

  const altLabel = frame.title || t("frameNumber")

  return (
    <motion.div
      ref={setNodeRef}
      style={style}
      initial={{ opacity: 0, scale: 0.9 }}
      animate={{ opacity: 1, scale: 1 }}
      transition={{ delay: index * 0.05, duration: 0.3 }}
      onClick={() => onSelect?.(frame.id)}
      className={`group relative cursor-pointer overflow-hidden rounded-xl transition-all duration-300 ${
        isDragging
          ? "opacity-50 scale-105 shadow-2xl rotate-2"
          : isSelected
            ? "ring-2 ring-primary shadow-lg"
            : "hover:shadow-xl"
      }`}
    >
      {/* Draggable Image */}
      <div
        {...attributes}
        {...listeners}
        className="relative aspect-video cursor-grab overflow-hidden bg-muted active:cursor-grabbing touch-none"
      >
        <img
          src={frame.imageUrl}
          alt={`${altLabel} ${frame.frameNumber}`}
          className="h-full w-full object-cover transition-transform duration-300 group-hover:scale-105"
        />

        {/* Frame Number Overlay */}
        <div className="absolute left-2 top-2 rounded-lg bg-black/70 px-2.5 py-1 text-xs font-bold text-white backdrop-blur-sm">
          {frame.frameNumber}
        </div>

        {/* Drag Indicator */}
        <div className="absolute right-2 top-2 flex items-center gap-1 rounded-lg bg-black/70 px-1.5 py-1 opacity-0 backdrop-blur-sm transition-opacity group-hover:opacity-100">
          <GripVertical className="h-3.5 w-3.5 text-white" strokeWidth={2} />
        </div>

        {/* Selection Indicator */}
        {isSelected && <div className="absolute inset-0 border-2 border-primary bg-primary/5" />}
      </div>
    </motion.div>
  )
}
