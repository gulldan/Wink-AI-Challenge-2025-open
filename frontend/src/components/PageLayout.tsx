import type { ReactNode } from "react"
import { Header } from "@/components/Header"

interface PageLayoutProps {
  children: ReactNode
  maxWidth?: "sm" | "md" | "lg" | "xl" | "2xl" | "full"
  className?: string
}

const maxWidthClasses = {
  sm: "max-w-3xl",
  md: "max-w-4xl",
  lg: "max-w-5xl",
  xl: "max-w-6xl",
  "2xl": "max-w-7xl",
  full: "max-w-full",
}

export const PageLayout = ({ children, maxWidth = "xl", className = "" }: PageLayoutProps) => (
  <div className="min-h-screen bg-slate-50">
    <Header />
    <main
      className={`mx-auto flex w-full ${maxWidthClasses[maxWidth]} flex-col gap-6 px-4 py-10 lg:px-8 lg:py-14 ${className}`}
    >
      {children}
    </main>
  </div>
)
