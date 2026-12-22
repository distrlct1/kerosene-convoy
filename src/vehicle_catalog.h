#pragma once

#ifdef CONVOY_WITH_VICEHOOK

#include "convoy_types.h"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace convoy {

// Queries ViceHook vehicle catalog JSON and caches ModelKey -> display name.
class VehicleCatalog {
public:
    std::string get_display_name(ModelKey key);

private:
    void ensure_loaded();

    bool loaded_ = false;
    std::unordered_map<uint64_t, std::string> name_cache_;
};

} // namespace convoy

#endif // CONVOY_WITH_VICEHOOK
