// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <intrin.h>

namespace flvr {
using EyeSlots = std::array<void*, 2>;

inline bool both_eyes(const EyeSlots& eyes) {
    return eyes[0] && eyes[1] && eyes[0] != eyes[1];
}

inline bool no_eyes(const EyeSlots& eyes) {
    return !eyes[0] && !eyes[1];
}

enum class GraphRegistration { Wait, Reuse, Populate };

inline GraphRegistration graph_registration(const EyeSlots& expected, const EyeSlots& registered, bool owned) {
    if (!both_eyes(expected)) return GraphRegistration::Wait;
    if (registered == expected) return GraphRegistration::Reuse;
    if (owned && no_eyes(registered)) return GraphRegistration::Populate;
    return GraphRegistration::Wait;
}

inline bool publish_empty_nodes(void* slots, const EyeSlots& nodes) {
    if (!slots || reinterpret_cast<uintptr_t>(slots) % 16 || !both_eyes(nodes)) return false;
    alignas(16) __int64 expected[2]{};
    return _InterlockedCompareExchange128(static_cast<volatile __int64*>(slots),
        reinterpret_cast<__int64>(nodes[1]),reinterpret_cast<__int64>(nodes[0]),expected) != 0;
}

// A native camera's destructor clears the slot by eye number, even when
// another scene has already replaced the instance. Preserve a newer occupant.
inline void* displaced_eye(void* owned, void* before, void* after) {
    return owned && before != owned && !after ? before : nullptr;
}
}
