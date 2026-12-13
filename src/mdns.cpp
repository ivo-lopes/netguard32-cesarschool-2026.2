#include "netguard.hpp"
#include <string_view>

namespace ng {
namespace {
using Label = std::string_view;

char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
bool same(Label a, Label b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (lower(a[i]) != lower(b[i])) return false;
    return true;
}

// Só referências transitórias ao datagrama. Nomes longos ainda são validados.
struct Name {
    Label parts[5];
    size_t count = 0;
    bool service(size_t offset) const {
        if (count != offset + 3 || !same(parts[offset + 2], "local") ||
            !(same(parts[offset + 1], "_tcp") || same(parts[offset + 1], "_udp"))) return false;
        const auto s = parts[offset];
        if (s.size() < 2 || s.size() > 16 || s[0] != '_' || s[1] == '-' ||
            s.back() == '-') return false;
        bool letter = false;
        for (size_t i = 1; i < s.size(); ++i) {
            const char c = lower(s[i]);
            if (c >= 'a' && c <= 'z') letter = true;
            else if (!(c >= '0' && c <= '9') && !(c == '-' && s[i-1] != '-')) return false;
        }
        return letter;
    }
};

struct Reader {
    const uint8_t *p;
    size_t size;
    uint16_t word(size_t i) const { return (p[i] << 8) | p[i + 1]; }

    bool name(size_t &cursor, Name &out) const {
        size_t i = cursor, expanded = 1, limit = size;
        bool jumped = false;
        while (i < limit) {
            const uint8_t len = p[i++];
            if (!len) {
                if (!jumped) cursor = i;
                return true;
            }
            if ((len & 0xc0) == 0xc0) {
                if (i >= limit) return false;
                const size_t offset = ((len & 63) << 8) | p[i];
                // O sufixo comprimido deve terminar antes deste nome.
                if (offset < 12 || offset >= i - 1) return false;
                if (!jumped) cursor = i + 1;
                limit = i - 1;
                i = offset;
                jumped = true;
            } else {
                expanded += len + 1;
                if (len > 63 || i + len > limit || expanded > 255) return false;
                if (out.count < 5)
                    out.parts[out.count] = Label(reinterpret_cast<const char *>(p + i), len);
                ++out.count;
                i += len;
            }
        }
        return false;
    }
};

bool servicePtr(const Name &owner, const Name &target, Label &kind) {
    if (owner.count == 4 && same(owner.parts[0], "_services") &&
        same(owner.parts[1], "_dns-sd") && same(owner.parts[2], "_udp") &&
        same(owner.parts[3], "local") && target.service(0)) {
        kind = target.parts[0];
        return true;
    }
    const size_t offset = owner.count == 5 && same(owner.parts[1], "_sub") ? 2 : 0;
    if (!owner.service(offset) || !target.service(1) ||
        !same(owner.parts[offset], target.parts[1]) ||
        !same(owner.parts[offset + 1], target.parts[2])) return false;
    kind = target.parts[1];
    return true;
}

uint8_t category(Label kind) {
    if (same(kind, "_ipp") || same(kind, "_ipps") || same(kind, "_printer") ||
        same(kind, "_pdl-datastream")) return printing;
    if (same(kind, "_airplay") || same(kind, "_raop") || same(kind, "_rtsp")) return media;
    return 0;
}
} // namespace

bool serviceResponse(const Datagram &d, uint8_t &categories) {
    categories = 0;
    if (!d.data || d.size < 12 || d.size > maxPacket || d.destination != multicast ||
        d.sourcePort != mdnsPort || d.source == d.self || d.source < 0x01000000 ||
        d.source >= 0xe0000000 || d.source >> 24 == 127) return false;

    const Reader r{d.data, d.size};
    // QR = resposta, operação padrão, sem truncamento nem RCODE de erro.
    if ((r.word(2) & 0xfa0f) != 0x8000) return false;
    size_t cursor = 12;
    for (unsigned i = 0; i < r.word(4); ++i) {
        Name question;
        if (!r.name(cursor, question) || cursor + 4 > r.size) return false;
        cursor += 4;
    }

    bool found = false;
    uint8_t mask = 0;
    for (size_t section : {6, 8, 10}) {
        for (unsigned i = 0; i < r.word(section); ++i) {
            Name owner, target;
            if (!r.name(cursor, owner) || cursor + 10 > r.size) return false;
            const auto type = r.word(cursor);
            const bool in = (r.word(cursor + 2) & 0x7fff) == 1;
            const bool live = r.word(cursor + 4) || r.word(cursor + 6);
            const size_t end = cursor + 10 + r.word(cursor + 8);
            cursor += 10;
            if (end > r.size) return false;
            Label kind;
            if (type == 12) { // PTR
                if (!r.name(cursor, target) || cursor != end) return false;
                servicePtr(owner, target, kind);
            } else if (type == 33) { // SRV, ignora prioridade, peso e porta
                if (cursor + 6 >= end) return false;
                cursor += 6;
                if (!r.name(cursor, target) || cursor != end) return false;
                if (target.count && owner.service(1)) kind = owner.parts[1];
            } else if (type == 16) { // TXT, apenas os comprimentos
                if (cursor == end) return false;
                while (cursor < end) cursor += 1 + r.p[cursor];
                if (cursor != end) return false;
                if (owner.service(1)) kind = owner.parts[1];
            } else if (in && ((type == 1 && end - cursor != 4) ||
                              (type == 28 && end - cursor != 16))) {
                return false;
            }
            if (section != 8 && in && live && !kind.empty()) {
                found = true;
                mask |= category(kind);
            }
            cursor = end;
        }
    }
    if (!found || cursor != r.size) return false;
    categories = mask;
    return true;
}
} // namespace ng
