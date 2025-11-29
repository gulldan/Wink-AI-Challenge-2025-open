#pragma once

#include <string>

#include "Db.h"

inline std::string taskObjectKey(const DbTask& t) {
  if (!t.source_url.empty()) {
    const std::string marker = "/documents/";
    auto              pos    = t.source_url.find(marker);
    if (pos != std::string::npos) {
      size_t key_start = pos + marker.size();
      size_t query_pos = t.source_url.find('?', key_start);
      if (query_pos != std::string::npos) {
        return t.source_url.substr(key_start, query_pos - key_start);
      }
      return t.source_url.substr(key_start);
    }
  }
  if (!t.filename.empty())
    return t.id + "/" + t.filename;
  return t.id;
}
