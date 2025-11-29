import descriptorBase64 from "./wink_descriptor.b64?raw"
import { createFileRegistry, fromBinary } from "@bufbuild/protobuf"
import { FileDescriptorSetSchema } from "@bufbuild/protobuf/wkt"

const decodeBase64 = (data: string): Uint8Array => {
  const cleaned = data.replace(/\s+/g, "")
  if (typeof atob === "function") {
    const binary = atob(cleaned)
    const array = new Uint8Array(binary.length)
    for (let i = 0; i < binary.length; i += 1) {
      array[i] = binary.charCodeAt(i)
    }
    return array
  }

  if (typeof Buffer !== "undefined") {
    return Uint8Array.from(Buffer.from(cleaned, "base64"))
  }

  throw new Error("Base64 decoding is not supported in this environment")
}

const descriptorSet = fromBinary(FileDescriptorSetSchema, decodeBase64(descriptorBase64))

export const winkRegistry = createFileRegistry(descriptorSet)

const UploadService = winkRegistry.getService("wink.v1.UploadService")
if (!UploadService) {
  throw new Error("wink.v1.UploadService descriptor is missing")
}

const TaskService = winkRegistry.getService("wink.v1.TaskService")
if (!TaskService) {
  throw new Error("wink.v1.TaskService descriptor is missing")
}

export { UploadService, TaskService }
