#pragma once
// Iterate only cached buffer views whose starting address precedes a dirty
// range's exclusive end. A view starting at or after end cannot intersect it.
// Earlier-starting views must still be checked for overlap by the caller,
// because their lengths vary and views can overlap each other.
#include <cstdint>
#include <utility>

namespace compat {
template<class Map, class Fn>
inline void visitViewsBefore(Map& views, uintptr_t exclusiveEnd, Fn&& fn) {
    const auto stop = views.lower_bound(exclusiveEnd);
    for (auto it = views.begin(); it != stop; ++it)
        fn(it->first, it->second);
}
}
