#include "netguard.hpp"
#include <cstdio>

namespace ng {
namespace {
bool unicastIpv4(uint32_t ip) {
    const uint32_t first = ip >> 24;
    return first >= 1 && first < 224 && first != 127;
}

size_t lowerBoundPort(const uint16_t *ports, size_t count, uint16_t port) {
    size_t low = 0, high = count;
    while (low < high) {
        const size_t mid = low + (high - low) / 2;
        if (ports[mid] < port) low = mid + 1;
        else high = mid;
    }
    return low;
}

size_t lowerBoundHost(const ScannedHost *hosts, size_t count, uint32_t ip) {
    size_t low = 0, high = count;
    while (low < high) {
        const size_t mid = low + (high - low) / 2;
        if (hosts[mid].ip < ip) low = mid + 1;
        else high = mid;
    }
    return low;
}

struct ServiceEntry {
    uint16_t port;
    const char *name;
};

constexpr ServiceEntry knownServices[] = {
    {21, "ftp"},
    {22, "ssh"},
    {23, "telnet"},
    {25, "smtp"},
    {53, "dns"},
    {80, "http"},
    {110, "pop3"},
    {139, "netbios"},
    {143, "imap"},
    {443, "https"},
    {445, "smb"},
    {465, "smtps"},
    {515, "lpd"},
    {548, "afp"},
    {554, "rtsp"},
    {587, "submission"},
    {631, "ipp"},
    {993, "imaps"},
    {995, "pop3s"},
    {1883, "mqtt"},
    {3306, "mysql"},
    {3389, "rdp"},
    {5000, "upnp"},
    {5357, "wsd"},
    {5432, "postgres"},
    {8000, "http-alt"},
    {8008, "cast"},
    {8080, "http-proxy"},
    {8443, "https-alt"},
    {8883, "mqtts"},
    {9100, "jetdirect"},
    {62078, "iphone-sync"}
};
} // namespace

void formatIpv4(uint32_t ip, char (&out)[16]) {
    std::snprintf(out, sizeof out, "%u.%u.%u.%u",
                  unsigned((ip >> 24) & 0xffu), unsigned((ip >> 16) & 0xffu),
                  unsigned((ip >> 8) & 0xffu), unsigned(ip & 0xffu));
}

uint32_t SubnetRange::targetAt(uint32_t index) const {
    if (!valid || index >= targetCount) return 0;
    if (gatewayOutside) {
        if (index == 0) return gateway;
        --index;
    }
    uint32_t ip = firstIp + index;
    if (ip >= self) ++ip;
    return ip;
}

SubnetRange planSubnet(uint32_t self, uint32_t mask, uint32_t gateway, uint16_t maxHosts) {
    SubnetRange out{};
    if (!maxHosts || !unicastIpv4(self) || mask < 0x80000000u || mask > 0xfffffffcu) return out;
    const uint32_t hostMask = ~mask;
    if ((hostMask & (hostMask + 1u)) != 0u) return out;
    const uint32_t network = self & mask, broadcast = self | hostMask;
    if (self == network || self == broadcast) return out;

    const uint32_t limit = maxHosts > maxSubnetHosts ? maxSubnetHosts : maxHosts;
    const uint32_t subnetFirst = network + 1u, subnetLast = broadcast - 1u;
    const uint64_t totalPeers = uint64_t(subnetLast) - uint64_t(subnetFirst);
    const bool validGw = unicastIpv4(gateway) && gateway != self &&
                         (gateway & mask) == network && gateway != network && gateway != broadcast;

    out.self = self;
    out.mask = mask;
    out.gateway = validGw ? gateway : 0;

    if (totalPeers <= limit) {
        out.firstIp = subnetFirst;
        out.lastIp = subnetLast;
        out.truncated = false;
    } else {
        out.truncated = true;
        const uint32_t block = self & 0xffffff00u;
        if (limit == maxSubnetHosts && self > block && self < (block | 0xffu) &&
            block + 1u >= subnetFirst && (block | 0xffu) - 1u <= subnetLast) {
            out.firstIp = block + 1u;
            out.lastIp = (block | 0xffu) - 1u;
        } else {
            const uint32_t half = limit / 2u;
            uint32_t first = self > subnetFirst + half ? self - half : subnetFirst;
            if (uint64_t(first) + limit > subnetLast)
                first = uint32_t(uint64_t(subnetLast) - limit);
            out.firstIp = first;
            out.lastIp = first + limit;
            if (validGw && (gateway < out.firstIp || gateway > out.lastIp)) {
                if (limit == 1u) {
                    out.firstIp = self;
                    out.lastIp = self;
                } else if (out.lastIp > self) {
                    --out.lastIp;
                } else {
                    ++out.firstIp;
                }
            }
        }
    }
    out.gatewayOutside = validGw && (gateway < out.firstIp || gateway > out.lastIp);
    out.targetCount = (out.lastIp - out.firstIp) + (out.gatewayOutside ? 1u : 0u);
    out.valid = out.targetCount > 0;
    return out;
}

uint8_t normalizePorts(const uint16_t *ports, size_t count, uint16_t (&out)[maxScanPorts]) {
    for (uint16_t &slot : out) slot = 0;
    if (!ports) return 0;
    uint8_t used = 0;
    const size_t limit = count > maxScanPorts ? maxScanPorts : count;
    for (size_t i = 0; i < limit; ++i) {
        const uint16_t p = ports[i];
        if (!p) continue;
        const size_t pos = lowerBoundPort(out, used, p);
        if (pos < used && out[pos] == p) continue;
        for (size_t j = used; j > pos; --j) out[j] = out[j - 1];
        out[pos] = p;
        ++used;
    }
    return used;
}

const char *portService(uint16_t port) {
    size_t low = 0, high = sizeof(knownServices) / sizeof(knownServices[0]);
    while (low < high) {
        const size_t mid = low + (high - low) / 2;
        if (knownServices[mid].port == port) return knownServices[mid].name;
        if (knownServices[mid].port < port) low = mid + 1;
        else high = mid;
    }
    return "tcp";
}

void Range::add(int value) {
    if (!count || value < low) low = value;
    if (!count || value > high) high = value;
    ++count;
    sum += value;
}

int Range::mean() const {
    const int half = int(count) / 2;
    return count ? (sum + (sum < 0 ? -half : half)) / int(count) : 0;
}

LinkStats Diagnostics::stats() const {
    LinkStats s;
    for (int dbm : signal) if (dbm) s.signal.add(dbm);
    unsigned streak = 0;
    int previous = 0;
    for (int result : echoes) {
        if (result) ++s.completed;
        if (result > 0) {
            s.rtt.add(result - 1);
            if (previous > 0)
                s.variation.add(result > previous ? result - previous : previous - result);
        }
        streak = result < 0 ? streak + 1 : 0;
        if (streak > s.longestLoss) s.longestLoss = streak;
        previous = result;
    }
    return s;
}

void Observation::startGateway(Gateway state) {
    if (report_.end == End::running && report_.diagnostics.gateway == Gateway::idle)
        report_.diagnostics.gateway = state;
}

void Observation::recordSignal(uint32_t elapsed, int dbm) {
    if (report_.end != End::running || elapsed >= windowMs || dbm >= 0 || dbm < -127) return;
    auto &sample = report_.diagnostics.signal[elapsed / 1000];
    if (!sample) sample = int8_t(dbm);
}

void Observation::recordEcho(unsigned slot, int result) {
    if (report_.end != End::running || report_.diagnostics.gateway != Gateway::started ||
        slot >= echoSlots || result < -1 || result > int(echoTimeout) + 1) return;
    auto &sample = report_.diagnostics.echoes[slot];
    if (!sample) sample = int16_t(result);
}

bool Observation::receive(const Datagram &packet, uint32_t elapsed) {
    uint8_t categories = 0;
    if (report_.end != End::running || elapsed >= windowMs ||
        elapsed < report_.duration || !serviceResponse(packet, categories)) return false;

    report_.duration = elapsed;
    ++report_.total;
    size_t i = 0;
    while (i < report_.count && report_.origins[i].ip != packet.source) ++i;
    if (i == capacity) {
        ++report_.unassigned;
        return true;
    }
    Origin &origin = report_.origins[i];
    if (i == report_.count) {
        // A posição de inserção já define a ordem temporal e o ID local.
        origin.ip = packet.source;
        origin.first = elapsed;
        ++report_.count;
    }
    origin.last = elapsed;
    ++origin.messages;
    origin.bytes += packet.size;
    origin.categories |= categories;
    return true;
}

void Observation::finish(End reason, uint32_t elapsed) {
    if (report_.end != End::running || reason == End::running) return;
    if (reason == End::complete && elapsed < windowMs) reason = End::receiverLost;
    if ((reason == End::noReceiver || reason == End::wifiBeforeStart) && report_.total) reason = End::receiverLost;
    report_.end = reason;
    if (elapsed > windowMs) elapsed = windowMs;
    if (elapsed > report_.duration) report_.duration = elapsed;
}

bool Observation::findOrInsertHost(uint32_t ip, size_t &index) {
    auto &scan = report_.scan;
    const size_t pos = lowerBoundHost(scan.hosts, scan.hostCount, ip);
    if (pos < scan.hostCount && scan.hosts[pos].ip == ip) {
        index = pos;
        return true;
    }
    if (scan.hostCount == scanCapacity) {
        ++scan.extraHosts;
        return false;
    }
    for (size_t j = scan.hostCount; j > pos; --j) scan.hosts[j] = scan.hosts[j - 1];
    scan.hosts[pos] = ScannedHost{};
    scan.hosts[pos].ip = ip;
    ++scan.hostCount;
    index = pos;
    return true;
}

bool Observation::beginScan(uint32_t self, uint32_t mask, uint32_t gateway, const ScanConfig &cfg) {
    auto &scan = report_.scan;
    if (scan.state != ScanState::idle) return false;
    scan.configuredPortCount = normalizePorts(cfg.ports, cfg.portCount, scan.configuredPorts);
    if (!cfg.enabled) {
        scan.state = ScanState::disabled;
        return false;
    }
    scan.subnet = planSubnet(self, mask, gateway, cfg.maxHosts);
    if (!scan.subnet.valid) {
        scan.state = ScanState::invalidNet;
        return false;
    }
    scan.state = ScanState::running;
    const uint32_t network = self & mask;
    const uint32_t broadcast = self | ~mask;
    for (size_t i = 0; i < report_.count; ++i) {
        const uint32_t ip = report_.origins[i].ip;
        if (unicastIpv4(ip) && ip != self && (ip & mask) == network && ip != network && ip != broadcast)
            recordHost(ip, viaMdns);
    }
    return true;
}

void Observation::countIpProbe(uint32_t count) {
    if (report_.scan.state == ScanState::running) report_.scan.ipsProbed += count;
}

void Observation::countTcpProbe(uint32_t count) {
    if (report_.scan.state == ScanState::running) report_.scan.tcpProbes += count;
}

bool Observation::recordHost(uint32_t ip, uint8_t discovery, int rttMs) {
    auto &scan = report_.scan;
    const uint8_t clean = discovery & (viaIcmp | viaArp | viaTcp | viaMdns);
    if (scan.state != ScanState::running || !clean || !unicastIpv4(ip) || ip == scan.subnet.self)
        return false;
    const uint32_t network = scan.subnet.self & scan.subnet.mask;
    const uint32_t broadcast = scan.subnet.self | ~scan.subnet.mask;
    if ((ip & scan.subnet.mask) != network || ip == network || ip == broadcast) return false;

    size_t idx = 0;
    if (!findOrInsertHost(ip, idx)) return false;
    ScannedHost &host = scan.hosts[idx];
    host.discovery |= clean;
    if (rttMs >= 0 && rttMs <= 30000 && (host.rttMs < 0 || rttMs < host.rttMs))
        host.rttMs = int16_t(rttMs);
    return true;
}

bool Observation::recordOpenPort(uint32_t ip, uint16_t port) {
    auto &scan = report_.scan;
    if (scan.state != ScanState::running || !port) return false;
    const size_t cfgPos = lowerBoundPort(scan.configuredPorts, scan.configuredPortCount, port);
    if (cfgPos >= scan.configuredPortCount || scan.configuredPorts[cfgPos] != port) return false;
    if (!recordHost(ip, viaTcp)) return false;

    const size_t hostPos = lowerBoundHost(scan.hosts, scan.hostCount, ip);
    if (hostPos >= scan.hostCount || scan.hosts[hostPos].ip != ip) return false;
    ScannedHost &host = scan.hosts[hostPos];
    const size_t pos = lowerBoundPort(host.openPorts, host.openCount, port);
    if (pos < host.openCount && host.openPorts[pos] == port) return true;
    if (host.openCount >= maxScanPorts) return false;
    for (size_t j = host.openCount; j > pos; --j) host.openPorts[j] = host.openPorts[j - 1];
    host.openPorts[pos] = port;
    ++host.openCount;
    ++scan.openPortTotal;
    return true;
}

void Observation::finishScan(ScanState reason, uint32_t durationMs) {
    auto &scan = report_.scan;
    if (scan.state != ScanState::running) return;
    if (reason != ScanState::complete && reason != ScanState::interrupted)
        reason = ScanState::interrupted;
    if (reason == ScanState::complete && scan.ipsProbed < scan.subnet.targetCount)
        reason = ScanState::interrupted;
    scan.state = reason;
    scan.durationMs = durationMs;
}

Decision Consent::poll(uint32_t elapsed, Key key, bool screenOk) {
    // A aprovação é um pulso, nunca uma autorização reutilizável.
    if (state_ != Decision::waiting)
        return state_ == Decision::approved ? Decision::blocked : state_;
    if (!screenOk || key == Key::fault) return state_ = Decision::blocked;
    if (elapsed >= 30000) return state_ = Decision::expired;
    if (raw_ != key) {
        raw_ = key;
        changed_ = elapsed;
    }
    if (elapsed - changed_ < 35) return state_;
    if (stable_ != raw_) {
        const Key previous = stable_;
        stable_ = raw_;
        if (stable_ == Key::released) {
            if (armed_ && previous == Key::confirm) return state_ = Decision::cancelled;
            armed_ = true;
        } else if (armed_) {
            down_ = changed_;
        }
    }
    if (armed_ && stable_ == Key::confirm && elapsed - down_ >= 2000)
        return state_ = Decision::approved;
    return state_;
}
} // namespace ng
