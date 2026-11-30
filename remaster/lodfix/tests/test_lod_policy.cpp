#include <cassert>
#include <cstdint>
#include "lodfix/lod_policy.hpp"

using lodfix::EntityState;
using lodfix::Entry;

static void test_all_children_rendered() {
    EntityState parent{3U, 3, false};
    EntityState c1{}, c2{}, c3{};
    Entry entries[]{{&parent, nullptr}, {&c1, &parent}, {&c2, &parent}, {&c3, &parent}};
    lodfix::KeepParentForPartialGroups(entries, entries + 4);
    assert(entries[0].entity == &parent);
    assert(entries[1].entity == &c1 && entries[2].entity == &c2 && entries[3].entity == &c3);
    assert(parent.rendered_children == 3 && !parent.displayed_super_low_lod);
}

static void test_none_rendered() {
    EntityState parent{2U, 0, false};
    EntityState c1{}, c2{};
    Entry entries[]{{&parent, nullptr}, {&c1, &parent}, {&c2, &parent}};
    lodfix::KeepParentForPartialGroups(entries, entries + 3);
    assert(entries[0].entity == &parent && entries[1].entity == &c1 && entries[2].entity == &c2);
    assert(parent.rendered_children == 0 && !parent.displayed_super_low_lod);
}

static void test_partial_keeps_parent_and_suppresses_children() {
    EntityState parent{3U, 1, false};
    EntityState c1{}, c2{}, c3{};
    Entry entries[]{{&parent, nullptr}, {&c1, &parent}, {&c2, &parent}, {&c3, &parent}};
    lodfix::KeepParentForPartialGroups(entries, entries + 4);
    assert(entries[0].entity == &parent);
    assert(entries[1].entity == nullptr && entries[2].entity == nullptr && entries[3].entity == nullptr);
    assert(parent.rendered_children == 0 && parent.displayed_super_low_lod);
}

static void test_alpha_below_255_is_not_counted() {
    // Two HD children exist, but only one alpha-255 child increments the count.
    EntityState parent{2U, 1, false};
    EntityState opaque{}, translucent{};
    Entry entries[]{{&parent, nullptr}, {&opaque, &parent}, {&translucent, &parent}};
    lodfix::KeepParentForPartialGroups(entries, entries + 3);
    assert(entries[1].entity == nullptr && entries[2].entity == nullptr);
    assert(parent.rendered_children == 0 && parent.displayed_super_low_lod);
}

static void test_single_child_is_unchanged() {
    EntityState parent{1U, 0, true};
    EntityState child{};
    Entry entries[]{{&parent, nullptr}, {&child, &parent}};
    lodfix::KeepParentForPartialGroups(entries, entries + 2);
    assert(entries[0].entity == &parent && entries[1].entity == &child);
    assert(parent.rendered_children == 0 && parent.displayed_super_low_lod);
}

int main() {
    test_all_children_rendered();
    test_none_rendered();
    test_partial_keeps_parent_and_suppresses_children();
    test_alpha_below_255_is_not_counted();
    test_single_child_is_unchanged();
    return 0;
}
