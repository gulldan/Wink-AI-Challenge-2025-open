import { Header } from "@/components/Header"
import { useLanguage } from "@/contexts/LanguageContext"

const Scene = () => {
  const { t } = useLanguage()

  return (
    <div className="relative min-h-screen bg-background">
      <div className="fixed inset-0 -z-10 overflow-hidden">
        <div className="absolute inset-0 bg-gradient-to-br from-white via-gray-50/50 to-white" />
      </div>
      <Header />
      <main className="container relative mx-auto flex min-h-screen flex-col items-center justify-center px-6 pt-24 pb-16">
        <div className="rounded-2xl border border-border/40 bg-white/70 p-10 text-center shadow-sm backdrop-blur-xl">
          <h1 className="mb-3 text-3xl font-semibold tracking-tight">{t("comingSoon")}</h1>
          <p className="text-sm text-muted-foreground">{t("comingSoonDescription")}</p>
        </div>
      </main>
    </div>
  )
}

export default Scene
