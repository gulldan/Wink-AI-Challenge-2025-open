#pragma once

#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>

namespace utils {

// JSON escaping utility (DRY - single implementation)
// Escapes special characters in JSON strings
inline std::string json_escape(std::string_view value) {
  std::ostringstream out;
  out.fill('0');
  for (unsigned char c : value) {
    switch (c) {
      case '"':
        out << "\\\"";
        break;
      case '\\':
        out << "\\\\";
        break;
      case '\b':
        out << "\\b";
        break;
      case '\f':
        out << "\\f";
        break;
      case '\n':
        out << "\\n";
        break;
      case '\r':
        out << "\\r";
        break;
      case '\t':
        out << "\\t";
        break;
      default:
        if (c < 0x20) {
          out << "\\u00" << std::hex << std::setw(2) << static_cast<int>(c) << std::dec;
        } else {
          out << static_cast<char>(c);
        }
    }
  }
  return out.str();
}

// Overload for std::string (convenience)
inline std::string json_escape(const std::string& value) {
  return json_escape(std::string_view(value));
}

}  // namespace utils
