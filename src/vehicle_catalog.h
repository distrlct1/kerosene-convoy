#pragma once

#include "convoy_types.h"

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>

namespace convoy {

// Resolves 64-bit vehicle ModelKey to display name using ViceHook catalogGet JSON
// (retried lazily until populated) with Kerosene vehicles.txt / vehicles_captured.txt fallback.
class VehicleCatalog {
public:
    using CatalogFetchFn = std::function<std::string()>;
    using ModelKeyFn = std::function<ModelKey(const char*)>;

    void set_catalog_fetcher(CatalogFetchFn fn);
    int parse_catalog_json(const std::string& json);
    int parse_kerosene_vehicles_txt(const std::string& text, const ModelKeyFn& resolve_key);
    void load_kerosene_vehicle_lists(const std::string& addon_data_dir, const ModelKeyFn& resolve_key);
    std::string get_display_name(ModelKey key);

private:
    void ensure_loaded();

    bool catalog_loaded_ = false;
    CatalogFetchFn fetcher_;
    std::unordered_map<uint64_t, std::string> name_cache_;
    std::unordered_map<uint64_t, bool> has_explicit_title_;
};

} // namespace convoy
