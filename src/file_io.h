#pragma once

#include <string>

namespace convoy {

// Atomic file write helper (writes temp file then MoveFileExW replace on Windows).
bool write_file_atomic(const std::string& path, const std::string& content);
bool read_file_text(const std::string& path, std::string& out);

} // namespace convoy
