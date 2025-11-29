import { useState } from "react"
import { motion, AnimatePresence } from "framer-motion"
import { Edit2, Trash2, ChevronDown } from "lucide-react"
import { useLanguage } from "@/contexts/LanguageContext"

interface StoryboardListItemProps {
  frame: {
    id: string
    imageUrl: string
    frameNumber: number
    title: string
    description: string
    notes?: string
  }
  onEdit: (id: string) => void
  onDelete: (id: string) => void
  index: number
  isSelected?: boolean
  onSelect?: (id: string) => void
}

export const StoryboardListItem = ({
  frame,
  onEdit,
  onDelete,
  index,
  isSelected = false,
  onSelect,
}: StoryboardListItemProps) => {
  const { t } = useLanguage()
  const [isExpanded, setIsExpanded] = useState(false)

  const handleSelect = () => {
    onSelect?.(frame.id)
  }

  return (
    <motion.div
      initial={{ opacity: 0, x: -20 }}
      animate={{ opacity: 1, x: 0 }}
      transition={{ delay: index * 0.05, duration: 0.3 }}
      className={`group relative mb-2 cursor-pointer overflow-hidden rounded-lg border transition-all ${
        isSelected
          ? "border-primary bg-primary/5 shadow-sm"
          : "border-border/40 bg-white/50 hover:border-primary/30 hover:bg-white/80"
      }`}
    >
      {/* Compact Header - Always Visible */}
      <div className="flex items-center gap-3 p-3">
        <button
          type="button"
          onClick={handleSelect}
          className="flex flex-1 items-center gap-3 text-left"
        >
          <div className="flex h-9 w-9 flex-shrink-0 items-center justify-center rounded-lg bg-primary/10 text-sm font-bold text-primary">
            {frame.frameNumber}
          </div>

          <div className="min-w-0 flex-1">
            <div className="truncate text-sm font-medium">{frame.description}</div>
            <div className="truncate text-xs text-muted-foreground">{frame.title}</div>
          </div>
        </button>

        <div className="flex items-center gap-1">
          <button
            type="button"
            onClick={(e) => {
              e.stopPropagation()
              setIsExpanded(!isExpanded)
            }}
            className={`flex h-7 w-7 items-center justify-center rounded-md transition-all ${
              isExpanded ? "bg-primary/10 text-primary" : "text-muted-foreground hover:bg-muted"
            }`}
          >
            <ChevronDown
              className={`h-4 w-4 transition-transform ${isExpanded ? "rotate-180" : ""}`}
              strokeWidth={2}
            />
          </button>

          <button
            type="button"
            onClick={(e) => {
              e.stopPropagation()
              onEdit(frame.id)
            }}
            className="flex h-7 w-7 items-center justify-center rounded-md text-muted-foreground opacity-0 transition-opacity hover:bg-muted hover:text-foreground group-hover:opacity-100"
          >
            <Edit2 className="h-3.5 w-3.5" strokeWidth={2} />
          </button>

          <button
            type="button"
            onClick={(e) => {
              e.stopPropagation()
              onDelete(frame.id)
            }}
            className="flex h-7 w-7 items-center justify-center rounded-md text-red-600 opacity-0 transition-opacity hover:bg-red-50 group-hover:opacity-100"
          >
            <Trash2 className="h-3.5 w-3.5" strokeWidth={2} />
          </button>
        </div>
      </div>

      {/* Expandable Details */}
      <AnimatePresence>
        {isExpanded && (
          <motion.div
            initial={{ height: 0, opacity: 0 }}
            animate={{ height: "auto", opacity: 1 }}
            exit={{ height: 0, opacity: 0 }}
            transition={{ duration: 0.2 }}
            className="overflow-hidden"
          >
            <div className="space-y-2 border-t border-border/40 bg-white/30 px-3 pb-3 pt-2">
              <div>
                <div className="mb-0.5 text-xs font-medium text-muted-foreground">
                  {t("action")}
                </div>
                <div className="text-sm leading-relaxed">{frame.description}</div>
              </div>

              {frame.notes && (
                <div>
                  <div className="mb-0.5 text-xs font-medium text-muted-foreground">
                    {t("notes")}
                  </div>
                  <div className="text-sm leading-relaxed text-muted-foreground">{frame.notes}</div>
                </div>
              )}
            </div>
          </motion.div>
        )}
      </AnimatePresence>
    </motion.div>
  )
}
