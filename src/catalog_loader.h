#pragma once

#include "convoy_types.h"

#include <cstddef>
#include <string>
#include <vector>

namespace convoy {

// Parses vehicles.txt / peds.txt lines: "category|model name" or "category|model name|0xKEY"
// Enforces kMaxCustomEntries (2,000) per category.
size_t parse_custom_catalog_txt(const std::string& text, std::vector<CustomCatalogEntry>& out);

} // namespace convoy
