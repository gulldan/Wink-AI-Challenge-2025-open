import type { ReactNode } from "react"

interface EmptyStateProps {
  title?: string
  description?: string
  icon?: ReactNode
  action?: ReactNode
}

export const EmptyState = ({ title, description, icon, action }: EmptyStateProps) => (
  <div className="flex flex-col items-center justify-center gap-4 rounded-2xl border border-dashed border-border/70 bg-white/70 p-10 text-center">
    {icon && <div className="text-muted-foreground">{icon}</div>}
    {title && <h3 className="text-lg font-semibold text-foreground">{title}</h3>}
    {description && <p className="text-sm text-muted-foreground">{description}</p>}
    {action && <div className="mt-2">{action}</div>}
  </div>
)
