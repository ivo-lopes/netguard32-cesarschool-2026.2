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

constexpr size_t scanCapacity = 64;
constexpr size_t maxScanPorts = 24;
constexpr uint16_t maxSubnetHosts = 254;

enum Category : uint8_t { printing = 1, media = 2 };
struct Origin {
    uint32_t ip, first, last, messages;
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

struct ScanConfig {
    bool enabled = true;
    uint16_t maxHosts = maxSubnetHosts; // Limite de IPs na sub-rede (até /24 = 254)
    uint16_t icmpTimeoutMs = 120;       // Prazo por lote de descoberta ICMP/ARP
    uint16_t portTimeoutMs = 320;       // Prazo de conexão TCP não bloqueante
    uint8_t concurrency = 8;            // Sockets TCP simultâneos por lote (1..8)
    uint8_t portCount = 20;
    uint16_t ports[maxScanPorts] = {
        21, 22, 23, 53, 80, 139, 443, 445, 515, 554,
        631, 1883, 3306, 3389, 5000, 8000, 8008, 8080, 8443, 9100
    };
};
namespace defaults {
inline constexpr ScanConfig scan{};
}

enum Discovery : uint8_t { viaIcmp = 1, viaArp = 2, viaTcp = 4, viaMdns = 8 };
enum class ScanState : uint8_t { idle, disabled, invalidNet, running, interrupted, complete };

struct SubnetRange {
    uint32_t self = 0, mask = 0, gateway = 0;
    uint32_t firstIp = 0, lastIp = 0;
    uint32_t targetCount = 0;
    bool gatewayOutside = false;
    bool truncated = false;
    bool valid = false;
    uint32_t targetAt(uint32_t index) const;
};

struct ScannedHost {
    uint32_t ip = 0;
    int16_t rttMs = -1; // -1 indica sem resposta ICMP
    uint8_t discovery = 0;
    uint8_t openCount = 0;
    uint16_t openPorts[maxScanPorts]{};
};

struct ScanReport {
    ScanState state = ScanState::idle;
    SubnetRange subnet{};
    uint16_t configuredPorts[maxScanPorts]{};
    uint8_t configuredPortCount = 0;
    uint32_t ipsProbed = 0;
    uint32_t tcpProbes = 0;
    uint32_t openPortTotal = 0;
    uint32_t durationMs = 0;
    uint32_t extraHosts = 0;
    size_t hostCount = 0;
    ScannedHost hosts[scanCapacity]{};
    bool attempted() const {
        return state == ScanState::complete || state == ScanState::interrupted;
    }
};

void formatIpv4(uint32_t ip, char (&out)[16]);
SubnetRange planSubnet(uint32_t self, uint32_t mask, uint32_t gateway, uint16_t maxHosts = maxSubnetHosts);
uint8_t normalizePorts(const uint16_t *ports, size_t count, uint16_t (&out)[maxScanPorts]);
const char *portService(uint16_t port);

enum class End { running, complete, noReceiver, wifiBeforeStart, receiverLost, wifiLost };
struct Report {
    Wifi wifi;
    Diagnostics diagnostics;
    Origin origins[capacity]{};
    size_t count = 0;
    uint32_t total = 0, unassigned = 0, duration = 0;
    End end = End::running;
    ScanReport scan{};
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
    bool findOrInsertHost(uint32_t ip, size_t &index);
public:
    explicit Observation(Wifi wifi) { report_.wifi = wifi; }
    void startGateway(Gateway state);
    void recordSignal(uint32_t elapsed, int dbm);
    void recordEcho(unsigned slot, int result);
    bool receive(const Datagram &packet, uint32_t elapsed);
    void finish(End reason, uint32_t elapsed);

    bool beginScan(uint32_t self, uint32_t mask, uint32_t gateway, const ScanConfig &cfg);
    void countIpProbe(uint32_t count = 1);
    void countTcpProbe(uint32_t count = 1);
    bool recordHost(uint32_t ip, uint8_t discovery, int rttMs = -1);
    bool recordOpenPort(uint32_t ip, uint16_t port);
    void finishScan(ScanState reason, uint32_t durationMs);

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
