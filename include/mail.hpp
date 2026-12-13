#pragma once
#include "netguard.hpp"

namespace ng {
struct Sink {
    virtual bool write(const char *data, size_t size) = 0;
    bool text(const char *s);
    bool format(const char *fmt, ...) __attribute__((format(printf, 2, 3)));
};

constexpr size_t jsonLimit = 65536;
bool json(const Report &report, Sink &out);
bool fits(const Report &report, size_t limit = jsonLimit);

struct Mail {
    const char *host;
    uint16_t port;
    const char *user, *password, *sender, *recipient, *ca, *timeServer;
    bool ready() const;
};
struct Channel : Sink {
    virtual int readByte() = 0;
    virtual bool healthy() = 0;
};
enum class Delivery { accepted, authRejected, recipientRejected, failed, uncertain };
Delivery smtp(Channel &tls, const Mail &settings, const Report &report);
} // namespace ng
