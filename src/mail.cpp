#include "mail.hpp"
#include <algorithm>
#include <cstring>
#include <ctime>
#include <strings.h>

namespace ng {
namespace {
bool address(const char *s) {
    const char *at = std::strchr(s, '@');
    if (!at || at == s || !at[1] || std::strchr(at + 1, '@') || std::strlen(s) > 100) return false;
    return s[std::strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._+-@")] == 0;
}

void encode(const uint8_t *p, size_t n, char *dest) {
    constexpr char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (size_t i = 0; i < n; i += 3) {
        const uint32_t a = p[i], b = i+1 < n ? p[i+1] : 0, c = i+2 < n ? p[i+2] : 0;
        *dest++ = table[a >> 2];
        *dest++ = table[((a & 3) << 4) | (b >> 4)];
        *dest++ = i+1 < n ? table[((b & 15) << 2) | (c >> 6)] : '=';
        *dest++ = i+2 < n ? table[c & 63] : '=';
    }
    *dest = 0;
}

class Attachment : public Sink {
    Sink &out_;
    uint8_t block_[57];
    size_t used_ = 0;
public:
    explicit Attachment(Sink &out) : out_(out) {}
    bool flush() {
        if (!used_) return true;
        char line[79];
        encode(block_, used_, line);
        std::strcat(line, "\r\n");
        used_ = 0;
        return out_.text(line);
    }
    bool write(const char *data, size_t n) override {
        while (n) {
            const size_t take = std::min(n, sizeof block_ - used_);
            std::memcpy(block_ + used_, data, take);
            used_ += take;
            data += take;
            n -= take;
            if (used_ == sizeof block_ && !flush()) return false;
        }
        return true;
    }
};

bool mime(Sink &out, const Mail &m, const Report &r) {
    std::time_t now = std::time(nullptr);
    std::tm utc{};
    char date[48];
    if (!gmtime_r(&now, &utc) ||
        !std::strftime(date, sizeof date, "%a, %d %b %Y %H:%M:%S +0000", &utc)) return false;
    Attachment part(out);
    return out.format("From: <%s>\r\nTo: <%s>\r\nDate: %s\r\n", m.sender, m.recipient, date) &&
           out.text("Subject: NetGuard32\r\nMIME-Version: 1.0\r\n"
                    "Content-Type: multipart/mixed; boundary=\"ng32-report\"\r\n\r\n"
                    "--ng32-report\r\nContent-Type: text/plain; charset=UTF-8\r\n\r\n"
                    "Relatorio de observacao local em anexo.\r\n"
                    "--ng32-report\r\nContent-Type: application/json; charset=UTF-8\r\n"
                    "Content-Disposition: attachment; filename=\"netguard32.json\"\r\n"
                    "Content-Transfer-Encoding: base64\r\n\r\n") &&
           json(r, part) && part.flush() && out.text("--ng32-report--\r\n");
}

// Só aceita respostas SMTP completas, inclusive a última linha após DATA.
int reply(Channel &tls, bool *plain = nullptr) {
    int code = 0;
    for (int lines = 0; lines < 32; ++lines) {
        char line[513];
        size_t n = 0;
        for (;;) {
            const int c = tls.readByte();
            if (c <= 0 || n >= 511 || c == '\n') return 0;
            if (c == '\r') {
                if (tls.readByte() != '\n') return 0;
                break;
            }
            line[n++] = char(c);
        }
        line[n] = 0;
        if (n < 3 || std::strspn(line, "0123456789") != 3 ||
            (n > 3 && line[3] != ' ' && line[3] != '-')) return 0;
        int current = (line[0]-'0')*100 + (line[1]-'0')*10 + (line[2]-'0');
        if (lines && code != current) return 0;
        code = current;
        if (plain && n >= 9 && strncasecmp(line + 4, "AUTH ", 5) == 0) {
            char *next = nullptr;
            for (char *s = strtok_r(line+9, " ", &next); s; s = strtok_r(nullptr, " ", &next))
                if (!strcasecmp(s, "PLAIN")) *plain = true;
        }
        if (line[3] != '-') return code;
    }
    return 0;
}

int authenticate(Channel &tls, const Mail &m) {
    const size_t u = std::strlen(m.user), p = std::strlen(m.password);
    uint8_t auth[240]{};
    char encoded[321];
    std::memcpy(auth + 1, m.user, u);
    std::memcpy(auth + 2 + u, m.password, p);
    encode(auth, u + p + 2, encoded);
    const bool sent = tls.text("AUTH PLAIN ") && tls.text(encoded) && tls.text("\r\n");
    for (volatile uint8_t &v : auth) v = 0;
    for (volatile char &v : encoded) v = 0;
    return sent ? reply(tls) : 0;
}
} // namespace

bool Mail::ready() const {
    return *host && port && *user && *password && *timeServer &&
           std::strlen(user) + std::strlen(password) <= 238 &&
           address(sender) && address(recipient) && std::strstr(ca, "-----BEGIN CERTIFICATE-----") &&
           host[std::strspn(host, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")] == 0;
}

Delivery smtp(Channel &tls, const Mail &m, const Report &r) {
    bool plain = false;
    if (!m.ready() || !fits(r) || !tls.healthy() || reply(tls) != 220 ||
        !tls.text("EHLO netguard32.invalid\r\n") || reply(tls, &plain) != 250 || !plain)
        return Delivery::failed;
    const int auth = authenticate(tls, m);
    if (auth >= 400) return Delivery::authRejected;
    if (auth != 235 || !tls.format("MAIL FROM:<%s>\r\n", m.sender) || reply(tls) != 250 ||
        !tls.format("RCPT TO:<%s>\r\n", m.recipient)) return Delivery::failed;
    const int recipient = reply(tls);
    if (recipient >= 400) return Delivery::recipientRejected;
    if ((recipient != 250 && recipient != 251) || !tls.text("DATA\r\n") || reply(tls) != 354 ||
        !mime(tls, m, r) || !tls.healthy()) return Delivery::failed;
    if (!tls.text(".\r\n")) return Delivery::uncertain;
    const int status = reply(tls);
    if (status == 250) {
        tls.text("QUIT\r\n");
        return Delivery::accepted;
    }
    return status >= 400 ? Delivery::failed : Delivery::uncertain;
}
} // namespace ng
