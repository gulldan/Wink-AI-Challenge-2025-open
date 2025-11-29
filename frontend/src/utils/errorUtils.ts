/**
 * Checks if an error is a 504 Gateway Timeout error
 * Connect RPC wraps HTTP errors, so we need to check both the error message and code
 */
export const isGatewayTimeoutError = (error: unknown): boolean => {
  if (!error) return false

  // Check if error has a message property
  const errorMessage = error instanceof Error ? error.message : String(error)

  // Check for 504 or Gateway Timeout in the message
  if (
    errorMessage.includes("504") ||
    errorMessage.includes("Gateway Timeout") ||
    errorMessage.includes("gateway timeout") ||
    errorMessage.toLowerCase().includes("timeout")
  ) {
    return true
  }

  // Check if error has a code property (Connect RPC error structure)
  const errorObj = error as { code?: string | number; message?: string }
  if (errorObj.code === 504 || errorObj.code === "504") {
    return true
  }

  return false
}

/**
 * Extracts a user-friendly error message from an error
 */
export const getErrorMessage = (error: unknown): string => {
  if (error instanceof Error) {
    return error.message
  }
  if (typeof error === "string") {
    return error
  }
  return "Произошла неизвестная ошибка"
}
