import type { QualityOption } from "../types"

interface QualitySelectorProps {
  options: QualityOption[]
  selected: string
  onSelect: (id: string) => void
}

export const QualitySelector = ({ options, selected, onSelect }: QualitySelectorProps) => {
  return (
    <div className="flex flex-wrap gap-1 text-xs font-medium text-muted-foreground">
      {options.map((option) => {
        const isActive = selected === option.id
        return (
          <button
            key={option.id}
            type="button"
            onClick={() => onSelect(option.id)}
            aria-pressed={isActive}
            className={`rounded-full px-3 py-1 transition ${
              isActive
                ? "bg-slate-900 text-white shadow"
                : "bg-slate-100 text-muted-foreground hover:text-foreground"
            }`}
          >
            {option.label}
          </button>
        )
      })}
    </div>
  )
}
