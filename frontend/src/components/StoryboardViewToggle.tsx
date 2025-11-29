import { Film, CircleDashed } from "lucide-react"
import { ToggleGroup, ToggleGroupItem } from "@/components/ui/toggle-group"
import { useLanguage } from "@/contexts/LanguageContext"

type ViewMode = "visual" | "list"

interface StoryboardViewToggleProps {
  value: ViewMode
  onChange: (value: ViewMode) => void
}

export const StoryboardViewToggle = ({ value, onChange }: StoryboardViewToggleProps) => {
  const { t } = useLanguage()

  return (
    <ToggleGroup
      type="single"
      value={value}
      onValueChange={(v) => v && onChange(v as ViewMode)}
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
  )
}
