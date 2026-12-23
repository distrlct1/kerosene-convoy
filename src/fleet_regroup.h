#pragma once

#include "convoy_unit.h"
#include "diagnostics.h"
#include "native_adapter.h"

#include <vector>

namespace convoy {

struct RegroupResult {
    int moved_count = 0;
    int total_active_count = 0;
    int found_count = 0;
    int replaced_count = 0;
    int fallback_count = 0;
    int skipped_delete_count = 0;
};

RegroupResult regroup_surviving_units_near(
    INativeAdapter& adapter,
    Diagnostics& diag,
    double now_s,
    std::vector<ConvoyUnit>& units,
    const Vec3& anchor_hint,
    float fallback_heading_rad,
    float spacing_m = 7.5f);

} // namespace convoy
