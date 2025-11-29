#pragma once

#include <string>

namespace task_service {
namespace export_utils {

// Placeholder constants for export formats
extern const unsigned char PNG_1x1[68];
extern const char          PDF_PLACEHOLDER[];
extern const unsigned char ZIP_PLACEHOLDER[];
extern const unsigned char PNG_BUNDLE_ZIP[];

// Utility functions for file/string operations
std::string safe_filename(const std::string& name);
std::string pdf_escape(const std::string& input);

}  // namespace export_utils
}  // namespace task_service
