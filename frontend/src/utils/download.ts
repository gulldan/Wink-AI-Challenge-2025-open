export const triggerDownload = (url: string, filename: string) => {
  const anchor = document.createElement("a")
  anchor.href = url
  anchor.download = filename
  document.body.appendChild(anchor)
  anchor.click()
  document.body.removeChild(anchor)
}

export const getFileExtension = (url: string, fallback = "png"): string => {
  return url.split(".").pop()?.split("?")[0] ?? fallback
}
