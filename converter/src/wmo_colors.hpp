#pragma once
#include <array>
#include <cstdint>
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace w3d {
// Classic group chunks use reversed FourCCs. Read the first complete MOCV
// independently of chunk ordering and the upstream loader's white fallback.
// Keep authored alpha intact; its rendering semantics are resolved separately.
inline std::vector<std::array<uint8_t, 4>> groupVertexColors(const std::vector<uint8_t>& b, size_t count) {
    for (size_t p = 0; p + 8 <= b.size();) {
        uint32_t len;
        std::memcpy(&len, &b[p + 4], 4);
        const bool isGroup = !std::memcmp(&b[p], "PGOM", 4);
        bool cutShort = false;
        if (len > b.size() - p - 8) {   // a MOGP longer than its file (Undercity group 144) is clamped, as in addDoodadMembership
            if (!isGroup) return {};
            len = uint32_t(b.size() - p - 8);
            cutShort = true;
        }
        if (isGroup && len >= 68) {
            const size_t end = p + 8 + len;
            for (size_t q = p + 8 + 68; q + 8 <= end;) {
                uint32_t n;
                std::memcpy(&n, &b[q + 4], 4);
                const size_t avail = end - q - 8;
                const bool isMocv = !std::memcmp(&b[q], "VCOM", 4);
                // A file cut off at most 3 bytes into its last colour (Undercity group 144 lacks one byte): that colour's
                // missing bytes read as 255 instead of losing every baked colour of the group.
                const bool shortMocv = isMocv && cutShort && n > avail && n - avail <= 3;
                if (n > avail && !shortMocv) return {};
                if (isMocv) {
                    if (!count || n % 4 || n / 4 != count) return {};
                    std::vector<std::array<uint8_t, 4>> colors(count);
                    for (size_t i = 0; i < count; ++i) {
                        uint8_t v[4] = {255, 255, 255, 255};
                        for (size_t k = 0; k < 4; ++k)
                            if (i * 4 + k < avail) v[k] = b[q + 8 + i * 4 + k];
                        colors[i] = {v[2], v[1], v[0], v[3]};
                    }
                    return colors;
                }
                q += 8 + n;
            }
            return {};
        }
        p += 8 + len;
    }
    return {};
}


 // Membership bits: indoor=1, exterior=2, ambiguous=4. A missing or
 // malformed group invalidates classification for the entire root.
 inline bool addDoodadMembership(const std::vector<uint8_t>& b, std::vector<uint8_t>& membership, const char** why = nullptr) {
    auto bad=[&](const char* r){ if(why) *why=r; return false; };
    for (size_t p=0; p+8<=b.size();) {
        uint32_t len; std::memcpy(&len,&b[p+4],4);
        const bool isGroup = !std::memcmp(&b[p],"PGOM",4);
        // Some Vanilla group files (Undercity's group 144) declare a MOGP longer than the file; the game and the
        // geometry reader accept that, so clamp it. Its subchunks are still checked strictly below.
        bool cutShort = false;   // the file ends inside the group: keep what lies before the cut
        if (len>b.size()-p-8) {
            if (!isGroup) return bad("chunk runs past the file");
            len = uint32_t(b.size()-p-8);
            cutShort = true;
        }
        if (isGroup) {
            if (len<68) return bad("group header shorter than 68 bytes");
            uint32_t flags; std::memcpy(&flags,&b[p+16],4);
            // The client queries a group's baked light unless it is EXTERIOR (0x8) or EXTERIOR_LIT (0x40) (wowdev.wiki/WMO/Rendering,
            // CMapObj::QueryLighting), so a group with neither flag is lit indoors even without the INTERIOR flag (0x2000).
            const uint8_t bit = (flags&0x8) ? ((flags&0x2000)?4:2) :
                (!(flags&0x40) ? 1 : 4);
            size_t end=p+8+len, q=p+76;
            bool found=false;
            std::vector<uint16_t> refs;
            for (; q+8<=end;) {
                uint32_t n; std::memcpy(&n,&b[q+4],4);
                if (n>end-q-8) {
                    if (cutShort) { q=end; break; }   // truncated tail (Undercity group 144)
                    return bad("subchunk runs past the group");
                }
                if (!std::memcmp(&b[q],"RDOM",4)) {
                    if (found || n%2) return bad("MODR repeated or odd-sized");
                    found=true;
                    for (size_t i=0;i<n;i+=2) {
                        uint16_t id=uint16_t(b[q+8+i]) | (uint16_t(b[q+9+i])<<8);
                        if (id>=membership.size()) return bad("MODR names a doodad past the root's MODD");
                        refs.push_back(id);
                    }
                }
                q+=8+n;
            }
            if (q!=end && !cutShort) return bad("bytes left over after the subchunks");
            if ((flags&0x800) && !found) return bad(cutShort ? "file cut off before the group's MODR" : "group flagged with doodads but has no MODR");
            for (auto id:refs) membership[id]|=bit;
            return true;
        }
        p+=8+len;
    }
    return bad("no MOGP chunk");
}
// A group file whose MOGP declares a few bytes more than the file holds (Undercity group 144 lacks the last byte of its MOCV)
// is rejected whole by WoWee's group loader: the building loses that room. Append the missing bytes as 255 (at most 3, so a
// real truncation is left alone). Returns how many bytes were appended.
inline size_t repairCutGroup(std::vector<uint8_t>& b) {
    for (size_t p = 0; p + 8 <= b.size();) {
        uint32_t len; std::memcpy(&len, &b[p + 4], 4);
        if (!std::memcmp(&b[p], "PGOM", 4)) {
            const size_t have = b.size() - p - 8;
            if (len <= have || len - have > 3) return 0;
            const size_t add = len - have;
            b.insert(b.end(), add, 255);
            return add;
        }
        if (len > b.size() - p - 8) return 0;
        p += 8 + len;
    }
    return 0;
}
// One line naming a group file's chunks and where the file ends, for the log of a group a reader could not use.
inline std::string describeGroupChunks(const std::vector<uint8_t>& b) {
    std::string out = "file " + std::to_string(b.size()) + " bytes:";
    size_t base = 0, end = b.size();
    for (size_t p = 0; p + 8 <= end;) {
        uint32_t len; std::memcpy(&len, &b[p + 4], 4);
        char id[5] = {char(b[p + 3]), char(b[p + 2]), char(b[p + 1]), char(b[p]), 0};
        const size_t left = b.size() - p - 8;
        out += " " + std::string(id) + "(" + std::to_string(len) + (len > left ? " but " + std::to_string(left) + " left" : "") + ")";
        if (!std::memcmp(&b[p], "PGOM", 4)) {   // look inside the group
            base = p + 76; end = std::min<size_t>(p + 8 + len, b.size());
            out += " [";
            int shown = 0;
            for (size_t q = base; q + 8 <= end && shown < 24; ++shown) {
                uint32_t n; std::memcpy(&n, &b[q + 4], 4);
                char sid[5] = {char(b[q + 3]), char(b[q + 2]), char(b[q + 1]), char(b[q]), 0};
                const size_t l = end - q - 8;
                out += std::string(shown ? " " : "") + sid + "(" + std::to_string(n) + (n > l ? " but " + std::to_string(l) + " left" : "") + ")";
                if (n > l) break;
                q += 8 + n;
            }
            out += "]";
            break;
        }
        if (len > left) break;
        p += 8 + len;
    }
    return out;
}
// MOGP flags of a group file (0 if there is no MOGP); 0x4 = the group carries vertex colours (MOCV).
inline uint32_t groupFlagsOf(const std::vector<uint8_t>& b) {
    for (size_t p = 0; p + 8 <= b.size();) {
        uint32_t len; std::memcpy(&len, &b[p + 4], 4);
        if (!std::memcmp(&b[p], "PGOM", 4)) {
            uint32_t f = 0;
            if (p + 20 <= b.size()) std::memcpy(&f, &b[p + 16], 4);
            return f;
        }
        if (len > b.size() - p - 8) return 0;
        p += 8 + len;
    }
    return 0;
}
inline bool indoorDoodad(uint8_t membership, bool complete) {
    // any indoor group that lists it makes it indoor (a crate shared by a cellar and a hall is lit like the room); only an
    // exterior-only or ambiguous placement keeps the outdoor sun
    return complete && (membership&1) && !(membership&4);
}
}
