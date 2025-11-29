import type { ReactNode } from "react"
import { ArrowUpRight } from "lucide-react"
import { cn } from "@/lib/utils"

interface PrimaryActionCardProps {
  title: string
  label?: string
  description?: string
  ctaLabel?: string
  icon?: ReactNode
  className?: string
  onClick?: () => void
}

export const PrimaryActionCard = ({
  label,
  title,
  description,
  ctaLabel,
  icon,
  className,
  onClick,
}: PrimaryActionCardProps) => {
  const showDetails = Boolean(label || description || icon)
  const showCta = Boolean(ctaLabel)

  const baseButtonClasses =
    "rounded-2xl border border-border/40 bg-gradient-to-br from-slate-900 via-slate-900 to-slate-800 p-6 text-left text-white shadow-lg shadow-slate-900/25"

  return (
    <button
      type="button"
      onClick={onClick}
      className={cn(
        "group relative flex h-full min-h-[220px] w-full flex-col gap-5 overflow-hidden",
        baseButtonClasses,
        "transition-transform hover:-translate-y-1 focus-visible:-translate-y-1 focus-visible:outline-none",
        "focus-visible:ring-2 focus-visible:ring-white/30 focus-visible:ring-offset-2 focus-visible:ring-offset-slate-900",
        className,
      )}
      aria-label={title}
    >
      {showDetails ? (
        <div className="space-y-4">
          <div className="flex items-center gap-3">
            {icon && (
              <span className="flex h-11 w-11 items-center justify-center rounded-2xl bg-white/10 text-white">
                {icon}
              </span>
            )}
            <div>
              {label && (
                <p className="text-[11px] font-semibold uppercase tracking-[0.35em] text-white/60">
                  {label}
                </p>
              )}
              <p className="text-xl font-semibold leading-tight text-white">{title}</p>
            </div>
          </div>
          {description && <p className="text-sm text-white/70">{description}</p>}
        </div>
      ) : (
        <div className="flex flex-1 items-center justify-center text-center">
          <p className="text-xl font-semibold text-white">{title}</p>
        </div>
      )}
      {showCta && (
        <div className="mt-auto inline-flex items-center gap-2 text-sm font-medium text-white">
          {ctaLabel}
          <ArrowUpRight
            className="h-4 w-4 transition-transform group-hover:translate-x-0.5 group-hover:-translate-y-0.5"
            strokeWidth={2}
          />
        </div>
      )}
      <div className="pointer-events-none absolute inset-0 opacity-0 transition-opacity duration-200 group-hover:opacity-20">
        <div className="absolute inset-0 bg-gradient-to-br from-white/30 via-transparent to-transparent blur-3xl" />
      </div>
    </button>
  )
}
