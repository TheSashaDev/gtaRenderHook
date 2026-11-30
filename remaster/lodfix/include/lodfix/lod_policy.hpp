#pragma once

#include <cstdint>

namespace lodfix {

// This deliberately mirrors only the state needed by ProcessLodRenderLists.
// A rendered count is incremented by the game only for model alpha == 255.
struct EntityState {
    std::uint8_t total_children = 0U;
    std::int8_t rendered_children = 0;
    bool displayed_super_low_lod = false;
};

struct Entry {
    EntityState* entity = nullptr;
    EntityState* lod_parent = nullptr;
};

[[nodiscard]] constexpr bool IsPartial(const EntityState& parent) noexcept {
    const auto rendered = static_cast<int>(parent.rendered_children);
    const auto total = static_cast<int>(parent.total_children);
    return total > 1 && rendered > 0 && rendered < total;
}

// Prepare an engine LOD list for the vanilla pass. Partial HD children are
// suppressed while the parent remains eligible for fallback rendering. This
// gives one representation, never a half-HLOD plus its parent, and is O(n)
// with no allocation. Complete, empty, and single-child groups are untouched.
inline void KeepParentForPartialGroups(Entry* begin, Entry* end) noexcept {
    if (begin == nullptr || end == nullptr || end < begin) {
        return;
    }

    // First suppress children while the parent's original count is intact.
    for (Entry* it = begin; it != end; ++it) {
        if (it->entity != nullptr && it->lod_parent != nullptr && IsPartial(*it->lod_parent)) {
            it->entity = nullptr;
        }
    }

    // Then make vanilla's final pass see zero rendered children on a partial
    // parent. Vanilla consequently takes its normal fallback path.
    for (Entry* it = begin; it != end; ++it) {
        if (it->entity != nullptr && IsPartial(*it->entity)) {
            it->entity->rendered_children = 0;
            it->entity->displayed_super_low_lod = true;
        }
    }
}

} // namespace lodfix
