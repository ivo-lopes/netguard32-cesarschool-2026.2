#pragma once
#include <cstddef>
#include <cstdint>

namespace ng {
constexpr uint32_t windowMs = 60000;
constexpr size_t capacity = 64;
constexpr size_t maxPacket = 9000;
constexpr uint32_t multicast = 0xe00000fb; // IPv4 em ordem do host
constexpr uint16_t mdnsPort = 5353;
constexpr unsigned signalSlots = windowMs / 1000;
constexpr unsigned echoPeriod = 2000, echoTimeout = 700;
constexpr unsigned echoSlots = windowMs / echoPeriod;

enum Category : uint8_t { printing = 1, media = 2 };
struct Origin {
    uint32_t first, last, messages;
    uint64_t bytes;
    uint8_t categories;
};
struct Wifi {
    const char *protection = "Desconhecido"; // Apenas rótulos internos
    int channel = 0;
    int rssi = 0;
    const char *phy = "Desconhecido";
    uint32_t connectMs = 0;
};
enum class Gateway { idle, absent, failed, started };
struct Range {
    unsigned count = 0;
    int low = 0, high = 0, sum = 0;
    void add(int value);
    int mean() const;
};
struct LinkStats {
    Range signal, rtt, variation;
    unsigned completed = 0, longestLoss = 0;
    unsigned missed() const { return completed - rtt.count; }
    unsigned lossTenths() const { return completed ? (1000 * missed() + completed/2) / completed : 0; }
};
struct Diagnostics {
    Gateway gateway = Gateway::idle;
    int8_t signal[signalSlots]{};  // zero indica amostra ausente
    int16_t echoes[echoSlots]{};  // zero pendente, -1 sem resposta, positivo RTT + 1
    LinkStats stats() const;
};
enum class End { running, complete, noReceiver, wifiBeforeStart, receiverLost, wifiLost };
struct Report {
    Wifi wifi;
    Diagnostics diagnostics;
    Origin origins[capacity]{};
    size_t count = 0;
    uint32_t total = 0, unassigned = 0, duration = 0;
    End end = End::running;
    bool available() const { return end != End::noReceiver && end != End::wifiBeforeStart; }
};

struct Datagram {
    uint32_t source, destination, self;
    uint16_t sourcePort;
    const uint8_t *data;
    size_t size;
};
bool serviceResponse(const Datagram &packet, uint8_t &categories);

class Observation {
    Report report_;
    uint32_t keys_[capacity]{};
public:
    explicit Observation(Wifi wifi) { report_.wifi = wifi; }
    void startGateway(Gateway state);
    void recordSignal(uint32_t elapsed, int dbm);
    void recordEcho(unsigned slot, int result);
    bool receive(const Datagram &packet, uint32_t elapsed);
    void finish(End reason, uint32_t elapsed);
    const Report &report() const { return report_; }
};

// Entradas lógicas. O adaptador físico da revisão é que lê os GPIOs.
enum class Key { released, confirm, fault };
enum class Decision { waiting, cancelled, expired, approved, blocked };
class Consent {
    Key raw_ = Key::fault, stable_ = Key::fault;
    uint32_t changed_ = 0, down_ = 0;
    bool armed_ = false;
    Decision state_ = Decision::waiting;
public:
    Decision poll(uint32_t elapsed, Key key, bool screenOk);
};
} // namespace ng
