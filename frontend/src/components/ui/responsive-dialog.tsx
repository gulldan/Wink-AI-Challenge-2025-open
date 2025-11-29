import { forwardRef } from "react"
import { DialogContent, type DialogContentProps } from "@/components/ui/dialog"
import { cn } from "@/lib/utils"

export const ResponsiveDialogContent = forwardRef<HTMLDivElement, DialogContentProps>(
  ({ className, ...props }, ref) => (
    <DialogContent
      ref={ref}
      className={cn(
        "left-1/2 top-1/2 w-[94vw] max-w-[1200px] -translate-x-1/2 -translate-y-1/2 sm:top-[2.5vh] sm:-translate-y-0 sm:w-[min(96vw,1200px)] sm:max-w-[1200px] max-h-[95vh] flex flex-col overflow-hidden rounded-3xl border border-border/50 bg-background/95 p-0 shadow-2xl",
        className,
      )}
      {...props}
    />
  ),
)

ResponsiveDialogContent.displayName = "ResponsiveDialogContent"
