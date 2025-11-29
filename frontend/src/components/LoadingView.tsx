import { Header } from "@/components/Header"

interface LoadingViewProps {
  message: string
}

export const LoadingView = ({ message }: LoadingViewProps) => (
  <div className="min-h-screen bg-slate-900/5">
    <Header />
    <main className="flex min-h-[70vh] items-center justify-center px-4 text-center text-sm text-muted-foreground">
      {message}
    </main>
  </div>
)
