#pragma once
#include <cstdint>
#include <cstddef>
#include <map>

namespace compat {
// Exact, immutable geometry ranges declared by the owner. Never infer a
// range from the containing allocation (terrain slots share a large pool).
struct GeometrySpan {
    uint32_t bytes = 0;
    uint8_t indexWidth = 0; // zero = vertex data; otherwise bytes per index
};
inline bool fitsRange(uintptr_t base, uint32_t bytes, uintptr_t address, uint64_t need) {
    return address >= base && address - base <= bytes && need &&
           need <= bytes - (address - base);
}
inline bool matchesSpan(uintptr_t base, const GeometrySpan& span, uintptr_t address,
                        uint32_t need, uint8_t indexWidth) {
    return span.indexWidth == indexWidth && fitsRange(base, span.bytes, address, need) &&
           (indexWidth ? (address - base) % indexWidth == 0 : address == base);
}
using GeometrySpans = std::map<uintptr_t, GeometrySpan>;
inline GeometrySpans::const_iterator findSpan(const GeometrySpans& spans, uintptr_t address,
                                               uint32_t need, uint8_t width) {
    auto i = spans.upper_bound(address);
    if (i == spans.begin()) return spans.end();
    --i;
    return matchesSpan(i->first, i->second, address, need, width) ? i : spans.end();
}
// No overlapping declarations: a subrange must never accidentally select
// another asset's GL buffer. Repeated exact declarations are harmless.
inline bool declareSpan(GeometrySpans& spans, uintptr_t address, GeometrySpan span) {
    if (!span.bytes || (span.indexWidth != 0 && span.indexWidth != 1 && span.indexWidth != 2) ||
        (span.indexWidth && (address % span.indexWidth || span.bytes % span.indexWidth))) return false;
    auto next = spans.lower_bound(address);
    if (next != spans.end() && next->first == address)
        return next->second.bytes == span.bytes && next->second.indexWidth == span.indexWidth;
    if (next != spans.end() && next->first - address < span.bytes) return false;
    if (next != spans.begin()) {
        auto prev = std::prev(next);
        if (address - prev->first < prev->second.bytes) return false;
    }
    spans.emplace_hint(next, address, span);
    return true;
}
inline uint64_t indexRangeKey(uint32_t offset, uint32_t count) {
    return (uint64_t(offset) << 32) | count;
}
}
