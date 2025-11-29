import { motion } from "framer-motion"
import { Film } from "lucide-react"
import { useNavigate } from "react-router-dom"
import { useLanguage } from "@/contexts/LanguageContext"
import { useApi } from "@/contexts/ApiProvider"
import { Tooltip, TooltipContent, TooltipTrigger } from "@/components/ui/tooltip"
import { Server } from "lucide-react"
import { NotificationBell } from "@/components/NotificationBell"

export const Header = () => {
  const navigate = useNavigate()
  const { language, setLanguage, t } = useLanguage()
  const { status } = useApi()

  const statusTone =
    status === "online"
      ? "text-emerald-600 border-emerald-200 bg-emerald-50"
      : status === "offline"
        ? "text-red-600 border-red-200 bg-red-50"
        : "text-amber-600 border-amber-200 bg-amber-50"

  return (
    <motion.header
      initial={{ y: -20, opacity: 0 }}
      animate={{ y: 0, opacity: 1 }}
      transition={{ duration: 0.6, ease: [0.22, 1, 0.36, 1] }}
      className="fixed top-0 left-0 right-0 z-50 border-b border-border/40 bg-white/80 backdrop-blur-xl"
    >
      <div className="container mx-auto flex h-16 items-center justify-between px-6">
        <button
          type="button"
          onClick={() => navigate("/")}
          className="flex items-center gap-3 transition-opacity hover:opacity-80"
        >
          <div className="flex h-9 w-9 items-center justify-center rounded-xl bg-primary">
            <Film className="h-5 w-5 text-primary-foreground" strokeWidth={2} />
          </div>
          <span className="text-lg font-semibold tracking-tight">{t("appName")}</span>
        </button>

        <div className="flex items-center gap-3">
          <Tooltip>
            <TooltipTrigger asChild>
              <span
                className={`inline-flex items-center gap-1 rounded-full border px-3 py-1 text-xs font-semibold ${statusTone}`}
              >
                <Server className="h-3.5 w-3.5" strokeWidth={2} />
                {status === "offline" ? t("systemStatusOffline") : t("systemStatusOnline")}
              </span>
            </TooltipTrigger>
            <TooltipContent>
              <p>{status === "offline" ? t("apiOfflineNotice") : t("systemStatusOnline")}</p>
            </TooltipContent>
          </Tooltip>
          <NotificationBell />
          <button
            type="button"
            onClick={() => setLanguage(language === "ru" ? "en" : "ru")}
            className="rounded-xl border border-border/40 bg-white/50 px-4 py-2 text-sm font-medium backdrop-blur-xl transition-all hover:border-border/60"
          >
            {language === "ru" ? "RU" : "EN"}
          </button>
        </div>
      </div>
    </motion.header>
  )
}
