import { useState } from "react"
import { motion } from "framer-motion"
import { Upload } from "lucide-react"
import { toast } from "sonner"
import { useLanguage } from "@/contexts/LanguageContext"

interface FileUploadProps {
  onFileUpload: (file: File) => Promise<void>
  isUploading?: boolean
  disableSuccessToast?: boolean
}

const ALLOWED_EXTENSIONS = [".pdf", ".doc", ".docx"]

export const FileUpload = ({
  onFileUpload,
  isUploading = false,
  disableSuccessToast = false,
}: FileUploadProps) => {
  const [isDragging, setIsDragging] = useState(false)
  const { t } = useLanguage()

  const processFile = async (file: File | undefined) => {
    if (!file) return
    const hasValidMime =
      file.type === "application/pdf" ||
      file.type === "application/msword" ||
      file.type === "application/vnd.openxmlformats-officedocument.wordprocessingml.document"
    const hasValidExtension = ALLOWED_EXTENSIONS.some((extension) =>
      file.name.toLowerCase().endsWith(extension),
    )

    if (!hasValidMime && !hasValidExtension) {
      toast.error(t("onlyPdfWord"))
      return
    }

    try {
      await onFileUpload(file)
      if (!disableSuccessToast) {
        toast.success(t("fileUploaded"))
      }
    } catch (error) {
      console.error(error)
      toast.error(t("uploadFailed"))
    }
  }

  const handleDrop = (event: React.DragEvent) => {
    event.preventDefault()
    setIsDragging(false)
    processFile(event.dataTransfer.files[0])
  }

  const handleFileInput = (event: React.ChangeEvent<HTMLInputElement>) => {
    processFile(event.target.files?.[0])
  }

  return (
    <motion.div
      initial={{ opacity: 0, y: 20 }}
      animate={{ opacity: 1, y: 0 }}
      transition={{ duration: 0.6, ease: [0.22, 1, 0.36, 1] }}
      className={`relative overflow-hidden rounded-2xl border transition-all duration-300 ${
        isDragging
          ? "border-primary bg-primary/5 scale-[1.01]"
          : "border-border/40 bg-white/50 backdrop-blur-xl hover:border-primary/30"
      } ${isUploading ? "opacity-70" : ""}`}
      onDragOver={(event) => {
        event.preventDefault()
        setIsDragging(true)
      }}
      onDragLeave={() => setIsDragging(false)}
      onDrop={handleDrop}
    >
      <div className="flex flex-col items-center justify-center px-8 py-20">
        <motion.div
          whileHover={{ scale: isUploading ? 1 : 1.05 }}
          whileTap={{ scale: isUploading ? 1 : 0.95 }}
          className="mb-8 rounded-2xl bg-gradient-to-br from-gray-50 to-gray-100 p-6"
        >
          <Upload className="h-8 w-8 text-gray-700" strokeWidth={1.5} />
        </motion.div>

        <h3 className="mb-3 text-2xl font-medium tracking-tight">{t("dropScript")}</h3>
        <p className="mb-8 max-w-md text-center text-[15px] leading-relaxed text-muted-foreground">
          {t("uploadDescription")}
        </p>

        <input
          type="file"
          accept=".pdf,.doc,.docx"
          onChange={handleFileInput}
          className="hidden"
          id="file-upload"
          disabled={isUploading}
        />
        <label
          htmlFor="file-upload"
          className={`cursor-pointer ${isUploading ? "pointer-events-none opacity-70" : ""}`}
        >
          <motion.div
            whileHover={{ scale: isUploading ? 1 : 1.02 }}
            whileTap={{ scale: isUploading ? 1 : 0.98 }}
            className="inline-flex items-center gap-2 rounded-full bg-primary px-6 py-3 text-[15px] font-medium text-primary-foreground shadow-sm transition-shadow hover:shadow-md"
          >
            {isUploading ? t("uploading") : t("chooseFile")}
          </motion.div>
        </label>

        <p className="mt-6 text-xs text-muted-foreground">{t("dragDrop")}</p>
      </div>
    </motion.div>
  )
}
