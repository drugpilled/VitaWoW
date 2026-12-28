// identity_sanitize.h — the trust boundary for server-supplied identity strings.
//
// Realm names, character names and realm addresses arrive from whatever server the
// player pointed the client at, and then get persisted (login.cfg), turned into file
// names (character export) and connected to. None of that may let a hostile or broken
// server inject extra config lines, write outside the export folder, or smuggle an
// unbounded/malformed value into a later login. Everything server-supplied is
// sanitized and length-capped at ingest (net/client.cpp) and again at each write
// site (login.cfg, export) as defence in depth. Pure logic, so the PC test drives it.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace identity {

// Byte caps (UTF-8 aware truncation, never mid-sequence). Vanilla character names
// are 2-12 letters; the caps leave generous room for UTF-8 and private-server names
// while keeping every persisted line and file name small and round-trippable.
constexpr size_t kMaxRealmNameBytes = 64;
constexpr size_t kMaxCharacterNameBytes = 48;
constexpr size_t kMaxAccountBytes = 64;    // the login screen types at most 32
constexpr size_t kMaxHostBytes = 253;      // DNS name limit
constexpr size_t kMaxAddressBytes = 270;   // "[ipv6]:65535" / host + ":65535"

// Cut to at most maxBytes without splitting a UTF-8 sequence: a trailing partial
// sequence (lead byte plus too few continuation bytes) is dropped whole.
inline std::string capUtf8(std::string s, size_t maxBytes) {
    if (s.size() <= maxBytes) return s;
    s.resize(maxBytes);
    size_t i = s.size();
    size_t cont = 0;
    while (i > 0 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) { --i; ++cont; }
    if (i > 0) {
        const unsigned char lead = (unsigned char)s[i - 1];
        size_t need = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
        if (need > cont) s.resize(i - 1);
    } else if (cont) {
        s.clear();   // nothing but continuation bytes: not text at all
    }
    return s;
}

// A display name that is safe to persist one-per-line and to show: control bytes
// (newline, carriage return, NUL, tab, DEL, ...) become spaces, runs of spaces
// collapse, the ends are trimmed and the length is capped. A realm called
// "Foo\nserver=evil" becomes the single harmless line value "Foo server=evil".
inline std::string sanitizeDisplayName(const std::string& in, size_t maxBytes) {
    std::string out;
    out.reserve(in.size());
    bool space = true;   // trims the front too
    for (unsigned char c : in) {
        if (c < 0x20 || c == 0x7F) c = ' ';
        if (c == ' ') {
            if (space) continue;
            space = true;
        } else {
            space = false;
        }
        out += (char)c;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    out = capUtf8(out, maxBytes);
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// A single-token name for line-based records (the export "name <token>" line, which
// the importer reads with %s): whitespace and path separators cannot survive, so the
// token can neither inject a following record nor escape its folder. UTF-8 letters
// are kept as-is.
inline std::string sanitizeTokenName(const std::string& in, size_t maxBytes) {
    std::string out;
    out.reserve(in.size());
    for (unsigned char c : in) {
        if (c <= 0x20 || c == 0x7F || c == '/' || c == '\\') c = '_';
        out += (char)c;
    }
    return capUtf8(out, maxBytes);
}

// A file-name stem that stays inside its folder on every filesystem the game and the
// export folder meet (Vita, Windows, POSIX): no separators, no drive/ADS colon, no
// wildcards, no leading/trailing dots, no Windows device names, capped length.
// Returns "" when nothing usable remains; callers must refuse rather than guess.
inline std::string safeFileStem(const std::string& in, size_t maxBytes = kMaxCharacterNameBytes) {
    std::string out = sanitizeTokenName(in, maxBytes);
    for (char& c : out)
        if (c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
    for (size_t i = 0; i < out.size() && out[i] == '.'; ++i) out[i] = '_';
    while (!out.empty() && out.back() == '.') out.back() = '_';
    bool any = false;
    for (char c : out) any |= c != '_' && c != '.';
    if (!any) return std::string();
    // Windows device names are unusable as file names there, extension or not.
    std::string head = out.substr(0, out.find('.'));
    for (char& c : head)
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    static const char* kDevice[] = {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5",
                                    "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4",
                                    "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    for (const char* d : kDevice)
        if (head == d) { out += '_'; break; }
    return capUtf8(out, maxBytes);
}

// The account name as it will be sent: one bounded token, no controls or spaces, so
// the length fields in the auth challenge can never wrap and the name shown is the
// name sent (a hand-edited login.cfg cannot smuggle a longer one past the screen).
inline bool validAccount(const std::string& in) {
    if (in.empty() || in.size() > kMaxAccountBytes) return false;
    for (unsigned char c : in)
        if (c <= 0x20 || c == 0x7F) return false;
    return true;
}

namespace detail {

inline bool parsePort(const std::string& s, uint16_t& port) {
    if (s.empty() || s.size() > 5) return false;
    unsigned v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;   // no sign, no trailing junk
        v = v * 10 + (unsigned)(c - '0');
    }
    if (v == 0 || v > 65535) return false;
    port = (uint16_t)v;
    return true;
}

inline bool validIpv4(const std::string& s) {
    size_t at = 0;
    for (int part = 0; part < 4; ++part) {
        const size_t dot = part < 3 ? s.find('.', at) : std::string::npos;
        if (part < 3 && dot == std::string::npos) return false;
        const std::string num = s.substr(at, dot == std::string::npos ? dot : dot - at);
        if (num.empty() || num.size() > 3) return false;
        if (num.size() > 1 && num[0] == '0') return false;   // no octal-looking octets
        unsigned v = 0;
        for (char c : num) {
            if (c < '0' || c > '9') return false;
            v = v * 10 + (unsigned)(c - '0');
        }
        if (v > 255) return false;
        at = dot == std::string::npos ? s.size() : dot + 1;
    }
    return at == s.size();
}

// Shape check only (the resolver/connect does the authoritative parse): hex groups
// and colons, at most one "::", an optional trailing IPv4, no zone id.
inline bool validIpv6Shape(const std::string& s) {
    if (s.empty() || s.size() > 45 || s.find(':') == std::string::npos) return false;
    if (s.find(":::") != std::string::npos) return false;
    if (s.front() == ':' && (s.size() < 2 || s[1] != ':')) return false;
    if (s.back() == ':' && (s.size() < 2 || s[s.size() - 2] != ':')) return false;
    const size_t dc = s.find("::");
    if (dc != std::string::npos && s.find("::", dc + 2) != std::string::npos) return false;
    int groups = 0;
    size_t at = 0;
    while (at < s.size()) {
        const size_t colon = s.find(':', at);
        const std::string g = s.substr(at, colon == std::string::npos ? colon : colon - at);
        if (!g.empty()) {
            if (g.find('.') != std::string::npos) {
                if (colon != std::string::npos || !validIpv4(g)) return false;
                groups += 2;
            } else {
                if (g.size() > 4) return false;
                for (char c : g) {
                    const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                    if (!hex) return false;
                }
                ++groups;
            }
        }
        if (colon == std::string::npos) break;
        at = colon + 1;
    }
    return dc != std::string::npos ? groups < 8 : groups == 8;
}

inline bool validHostname(const std::string& s) {
    if (s.empty() || s.size() > kMaxHostBytes) return false;
    bool allNumericDots = true;
    for (unsigned char c : s) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                        c == '-' || c == '_' || c == '.';
        if (!ok) return false;
        if (!((c >= '0' && c <= '9') || c == '.')) allNumericDots = false;
    }
    if (allNumericDots) return validIpv4(s);   // "999.1.1.1" / "2130706433" are not names
    if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) return false;   // hex-IP form
    size_t at = 0;
    while (at < s.size()) {
        const size_t dot = s.find('.', at);
        const std::string label = s.substr(at, dot == std::string::npos ? dot : dot - at);
        if (label.empty() || label.size() > 63) {
            // One trailing dot (fully-qualified form) is fine; empty labels are not.
            if (!(label.empty() && dot == std::string::npos && at == s.size())) return false;
            if (dot != std::string::npos) return false;
            break;
        }
        if (label.front() == '-' || label.back() == '-') return false;
        if (dot == std::string::npos) break;
        at = dot + 1;
        if (at == s.size()) break;   // trailing dot
    }
    return true;
}

}  // namespace detail

// "host", "host:port", "[ipv6]", "[ipv6]:port" or a bare IPv6 address (default
// port). Strict: whitespace, controls, userinfo/path characters, trailing junk
// after the port and out-of-range ports are refused plainly instead of being
// half-parsed into a different endpoint than the one shown. On success host is the
// bare host (IPv6 without brackets).
inline bool parseHostPort(const std::string& in, uint16_t defPort, std::string& host, uint16_t& port) {
    host.clear();
    port = defPort;
    if (in.empty() || in.size() > kMaxAddressBytes) return false;
    for (unsigned char c : in)
        if (c <= 0x20 || c == 0x7F) return false;
    if (in.front() == '[') {
        const size_t close = in.find(']');
        if (close == std::string::npos) return false;
        host = in.substr(1, close - 1);
        if (!detail::validIpv6Shape(host)) return false;
        if (close + 1 == in.size()) return true;
        if (in[close + 1] != ':') return false;
        return detail::parsePort(in.substr(close + 2), port);
    }
    const size_t first = in.find(':');
    if (first == std::string::npos) {
        host = in;
        return detail::validHostname(host);
    }
    if (in.find(':', first + 1) != std::string::npos) {   // bare IPv6: no port to split off
        host = in;
        return detail::validIpv6Shape(host);
    }
    host = in.substr(0, first);
    return detail::validHostname(host) && detail::parsePort(in.substr(first + 1), port);
}

inline bool validHostPort(const std::string& in, uint16_t defPort) {
    std::string host;
    uint16_t port = 0;
    return parseHostPort(in, defPort, host, port);
}

// One canonical spelling ("host:port", "[ipv6]:port", host lower-cased) so a saved
// realm address can be compared with the one a server lists now: auto-join only
// ever reconnects to the exact endpoint the player picked before.
inline bool canonicalHostPort(const std::string& in, uint16_t defPort, std::string& out) {
    std::string host;
    uint16_t port = 0;
    if (!parseHostPort(in, defPort, host, port)) return false;
    for (char& c : host)
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    out = (host.find(':') != std::string::npos ? "[" + host + "]" : host) + ":" + std::to_string(port);
    return true;
}

}  // namespace identity
