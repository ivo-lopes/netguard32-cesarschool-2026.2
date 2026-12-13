#include "platform.hpp"
#include "lwip/icmp.h"
#include "lwip/inet_chksum.h"
#include "lwip/ip.h"
#include "lwip/sockets.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>

namespace ng {
namespace {
constexpr uint32_t arpSafeBatch = 6; // Mantém o lote abaixo de ARP_TABLE_SIZE (10) no lwIP

struct EchoPacket {
    struct icmp_echo_hdr hdr;
    uint8_t payload[8];
};

bool setNonBlocking(int fd) {
    const int flags = fcntl(fd, F_GETFL, 0);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

void closeReset(int &fd) {
    if (fd < 0) return;
    const linger rst{1, 0};
    setsockopt(fd, SOL_SOCKET, SO_LINGER, &rst, sizeof rst);
    close(fd);
    fd = -1;
}

void drainIcmp(int fd, uint16_t icmpId, const SubnetRange &subnet,
               const uint32_t (&sentAt)[maxSubnetHosts],
               bool (&icmpHit)[maxSubnetHosts], Observation &session) {
    uint8_t buf[96];
    for (;;) {
        sockaddr_in from{};
        socklen_t fromLen = sizeof from;
        const int n = recvfrom(fd, buf, sizeof buf, 0,
                               reinterpret_cast<sockaddr *>(&from), &fromLen);
        if (n <= 0) break;
        if (from.sin_family != AF_INET ||
            size_t(n) < sizeof(struct ip_hdr) + sizeof(struct icmp_echo_hdr)) continue;
        const auto *iphdr = reinterpret_cast<const struct ip_hdr *>(buf);
        const size_t hlen = IPH_HL_BYTES(iphdr);
        if (hlen < sizeof(struct ip_hdr) ||
            size_t(n) < hlen + sizeof(struct icmp_echo_hdr)) continue;
        const auto *echo = reinterpret_cast<const struct icmp_echo_hdr *>(buf + hlen);
        if (ICMPH_TYPE(echo) != ICMP_ER || ICMPH_CODE(echo) != 0 ||
            ntohs(echo->id) != icmpId) continue;
        const uint16_t seq = ntohs(echo->seqno);
        if (!seq || seq > subnet.targetCount || seq > maxSubnetHosts) continue;
        const uint32_t sender = ntohl(from.sin_addr.s_addr);
        if (subnet.targetAt(seq - 1) != sender) continue;
        const uint32_t now = nowMs();
        const int rtt = now >= sentAt[seq - 1] ? int(now - sentAt[seq - 1]) : 0;
        icmpHit[seq - 1] = true;
        session.recordHost(sender, viaIcmp, rtt);
    }
}

void waitIcmpBatch(int fd, uint16_t icmpId, const SubnetRange &subnet,
                   uint32_t batchBegin, uint32_t batchEnd, uint32_t timeoutMs,
                   const uint32_t (&sentAt)[maxSubnetHosts],
                   bool (&icmpHit)[maxSubnetHosts], Observation &session) {
    const uint32_t start = nowMs();
    while (online()) {
        drainIcmp(fd, icmpId, subnet, sentAt, icmpHit, session);
        bool allReplied = batchBegin < batchEnd;
        for (uint32_t k = batchBegin; k < batchEnd; ++k) {
            if (!icmpHit[k]) { allReplied = false; break; }
        }
        if (allReplied) break;
        const uint32_t elapsed = nowMs() - start;
        if (elapsed >= timeoutMs) break;
        const uint32_t waitMs = timeoutMs - elapsed > 20 ? 20 : timeoutMs - elapsed;
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(fd, &rfds);
        timeval tv{time_t(waitMs / 1000u), suseconds_t((waitMs % 1000u) * 1000u)};
        if (select(fd + 1, &rfds, nullptr, nullptr, &tv) < 0 && errno != EINTR) break;
    }
}

bool sweepSubnet(Observation &session, const ScanConfig &cfg, Panel &panel, bool &display) {
    const int fd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (fd < 0 || !setNonBlocking(fd)) {
        if (fd >= 0) close(fd);
        return false;
    }

    const auto &subnet = session.report().scan.subnet;
    const uint32_t timeoutMs = !cfg.icmpTimeoutMs ? 120u :
                               (cfg.icmpTimeoutMs > 2000u ? 2000u : cfg.icmpTimeoutMs);
    const uint16_t icmpId = uint16_t(0x4e47u ^ (nowMs() & 0xffffu));
    uint32_t sentAt[maxSubnetHosts]{};
    bool icmpHit[maxSubnetHosts]{};

    display = display && scanIpProgress(panel, session.report().scan);
    uint32_t lastDraw = nowMs();

    for (uint32_t idx = 0; idx < subnet.targetCount && online(); idx += arpSafeBatch) {
        const uint32_t end = idx + arpSafeBatch < subnet.targetCount ?
                             idx + arpSafeBatch : subnet.targetCount;
        for (uint32_t k = idx; k < end && online(); ++k) {
            const uint32_t targetIp = subnet.targetAt(k);
            EchoPacket pkt{};
            ICMPH_TYPE_SET(&pkt.hdr, ICMP_ECHO);
            ICMPH_CODE_SET(&pkt.hdr, 0);
            pkt.hdr.id = htons(icmpId);
            pkt.hdr.seqno = htons(uint16_t(k + 1));
            pkt.payload[0] = 'N';
            pkt.payload[1] = 'G';
            pkt.payload[2] = '3';
            pkt.payload[3] = '2';
            pkt.payload[4] = uint8_t((k >> 8) & 0xffu);
            pkt.payload[5] = uint8_t(k & 0xffu);
            pkt.hdr.chksum = inet_chksum(&pkt, sizeof pkt);

            sockaddr_in dst{};
            dst.sin_family = AF_INET;
            dst.sin_addr.s_addr = htonl(targetIp);
            sentAt[k] = nowMs();
            if (sendto(fd, &pkt, sizeof pkt, 0,
                       reinterpret_cast<sockaddr *>(&dst), sizeof dst) < 0 && errno == ENOMEM) {
                pauseMs(4);
                sentAt[k] = nowMs();
                sendto(fd, &pkt, sizeof pkt, 0, reinterpret_cast<sockaddr *>(&dst), sizeof dst);
            }
            session.countIpProbe(1);
        }

        waitIcmpBatch(fd, icmpId, subnet, idx, end, timeoutMs, sentAt, icmpHit, session);
        for (uint32_t k = idx; k < end; ++k) {
            const uint32_t targetIp = subnet.targetAt(k);
            if (arpResolved(targetIp)) session.recordHost(targetIp, viaArp);
        }

        if (display && nowMs() - lastDraw >= 250) {
            display = scanIpProgress(panel, session.report().scan);
            lastDraw = nowMs();
        }
    }

    if (online()) {
        waitIcmpBatch(fd, icmpId, subnet, 0, 0, 140, sentAt, icmpHit, session);
        display = display && scanIpProgress(panel, session.report().scan);
    }
    close(fd);
    return online();
}

bool scanHostPorts(uint32_t targetIp, const uint16_t *ports, uint8_t portCount,
                   uint8_t parallel, uint32_t timeoutMs, Observation &session) {
    struct Slot {
        int fd = -1;
        uint16_t port = 0;
        uint32_t started = 0;
    } slots[8];

    uint8_t nextIdx = 0, active = 0;
    bool ok = true;

    while ((nextIdx < portCount || active > 0) && online()) {
        while (nextIdx < portCount && active < parallel && online()) {
            int slotIdx = -1;
            for (uint8_t s = 0; s < parallel; ++s) {
                if (slots[s].fd < 0) { slotIdx = int(s); break; }
            }
            if (slotIdx < 0) break;

            int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (fd < 0) {
                if (active > 0) break;
                ok = false;
                break;
            }
            if (!setNonBlocking(fd)) {
                closeReset(fd);
                ok = false;
                break;
            }

            const uint16_t port = ports[nextIdx++];
            session.countTcpProbe(1);

            sockaddr_in remote{};
            remote.sin_family = AF_INET;
            remote.sin_port = htons(port);
            remote.sin_addr.s_addr = htonl(targetIp);
            const int rc = connect(fd, reinterpret_cast<sockaddr *>(&remote), sizeof remote);
            if (rc == 0) {
                session.recordOpenPort(targetIp, port);
                closeReset(fd);
            } else if (errno == EINPROGRESS || errno == EALREADY) {
                slots[slotIdx] = {fd, port, nowMs()};
                ++active;
            } else {
                if (errno == ECONNREFUSED) session.recordHost(targetIp, viaTcp);
                closeReset(fd);
            }
        }
        if (!ok) break;
        if (!active) continue;

        fd_set wfds, efds;
        FD_ZERO(&wfds);
        FD_ZERO(&efds);
        int maxFd = -1;
        uint32_t waitMs = 25;
        const uint32_t now = nowMs();
        for (uint8_t s = 0; s < parallel; ++s) {
            if (slots[s].fd < 0) continue;
            FD_SET(slots[s].fd, &wfds);
            FD_SET(slots[s].fd, &efds);
            if (slots[s].fd > maxFd) maxFd = slots[s].fd;
            const uint32_t age = now - slots[s].started;
            const uint32_t rem = age >= timeoutMs ? 1u : timeoutMs - age;
            if (rem < waitMs) waitMs = rem;
        }

        timeval tv{time_t(waitMs / 1000u), suseconds_t((waitMs % 1000u) * 1000u)};
        const int ready = select(maxFd + 1, nullptr, &wfds, &efds, &tv);
        const uint32_t checkNow = nowMs();

        for (uint8_t s = 0; s < parallel; ++s) {
            if (slots[s].fd < 0) continue;
            if (ready > 0 && (FD_ISSET(slots[s].fd, &wfds) || FD_ISSET(slots[s].fd, &efds))) {
                int err = 0;
                socklen_t len = sizeof err;
                if (getsockopt(slots[s].fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0) {
                    if (err == 0) {
                        session.recordOpenPort(targetIp, slots[s].port);
                        closeReset(slots[s].fd);
                        --active;
                        continue;
                    }
                    if (err != EINPROGRESS && err != EALREADY) {
                        if (err == ECONNREFUSED) session.recordHost(targetIp, viaTcp);
                        closeReset(slots[s].fd);
                        --active;
                        continue;
                    }
                }
            }
            if (checkNow - slots[s].started >= timeoutMs) {
                closeReset(slots[s].fd);
                --active;
            }
        }
    }

    for (auto &slot : slots) closeReset(slot.fd);
    return ok && online();
}
} // namespace

void scanNetwork(Observation &session, const ScanConfig &cfg, Panel &panel, bool &display) {
    if (!cfg.enabled) {
        session.beginScan(0, 0, 0, cfg);
        return;
    }
    LocalNet net{};
    if (!localNetwork(net) || !session.beginScan(net.self, net.mask, net.gateway, cfg)) return;

    const auto &scan = session.report().scan;
    char firstIp[16], lastIp[16];
    formatIpv4(scan.subnet.firstIp, firstIp);
    formatIpv4(scan.subnet.lastIp, lastIp);
    std::printf("NetGuard32 - Varrendo IPs %s-%s (%u alvos, %u portas TCP)\n",
                firstIp, lastIp, unsigned(scan.subnet.targetCount),
                unsigned(scan.configuredPortCount));

    const uint32_t start = nowMs();
    bool ok = sweepSubnet(session, cfg, panel, display);

    const uint8_t parallel = cfg.concurrency < 1 ? 1 : (cfg.concurrency > 8 ? 8 : cfg.concurrency);
    const uint32_t portTimeout = cfg.portTimeoutMs < 50 ? 50 :
                                 (cfg.portTimeoutMs > 3000 ? 3000 : cfg.portTimeoutMs);
    uint32_t lastDraw = 0;
    for (size_t i = 0; ok && i < session.report().scan.hostCount && online(); ++i) {
        if (display && (!i || nowMs() - lastDraw >= 200)) {
            display = scanPortProgress(panel, session.report().scan, i);
            lastDraw = nowMs();
        }
        const uint32_t hostIp = session.report().scan.hosts[i].ip;
        ok = scanHostPorts(hostIp, scan.configuredPorts, scan.configuredPortCount,
                           parallel, portTimeout, session);
    }
    if (ok && session.report().scan.hostCount && display)
        display = scanPortProgress(panel, session.report().scan, session.report().scan.hostCount - 1);

    session.finishScan(ok && online() ? ScanState::complete : ScanState::interrupted,
                       nowMs() - start);
}
} // namespace ng
