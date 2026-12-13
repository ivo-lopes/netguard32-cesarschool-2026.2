#include "platform.hpp"
#include <cstdio>
#include <cstring>

namespace ng {
namespace {
void countLine(char (&line)[32], const Report &r) {
    if (!r.available()) std::snprintf(line, sizeof line, "Origens indisponíveis");
    else if (r.unassigned) std::snprintf(line, sizeof line, "Origens 64+ (parcial)");
    else std::snprintf(line, sizeof line, "Origens %u", unsigned(r.count));
}

void fillBar(char (&bar)[21], uint32_t done, uint32_t total) {
    std::memcpy(bar, "[..................]", sizeof bar);
    if (!total) return;
    if (done > total) done = total;
    for (unsigned i = 1; i <= 18 && uint64_t(i) * total <= uint64_t(done) * 18ull; ++i)
        bar[i] = '#';
}

void formatHostLine(char (&line)[32], const ScannedHost &h) {
    char ip[16];
    formatIpv4(h.ip, ip);
    if (!h.openCount) {
        if (h.rttMs >= 0 && h.rttMs < 100)
            std::snprintf(line, sizeof line, "%s (%dms)", ip, int(h.rttMs));
        else if (h.rttMs >= 100)
            std::snprintf(line, sizeof line, "%s ativo", ip);
        else
            std::snprintf(line, sizeof line, "%s [%s]", ip,
                          (h.discovery & viaArp) ? "ARP" :
                          (h.discovery & viaMdns) ? "mDNS" : "TCP");
        return;
    }
    constexpr size_t maxChars = 23;
    std::snprintf(line, sizeof line, "%s:", ip);
    size_t len = std::strlen(line);
    uint8_t shown = 0;
    for (uint8_t i = 0; i < h.openCount; ++i) {
        char part[8];
        std::snprintf(part, sizeof part, "%s%u", shown ? "," : "", unsigned(h.openPorts[i]));
        const size_t partLen = std::strlen(part);
        const uint8_t left = uint8_t(h.openCount - 1u - i);
        char tail[8] = "";
        if (left) std::snprintf(tail, sizeof tail, "+%u", unsigned(left));
        if (len + partLen + std::strlen(tail) > maxChars) break;
        std::memcpy(line + len, part, partLen + 1);
        len += partLen;
        ++shown;
    }
    if (shown < h.openCount)
        std::snprintf(line + len, sizeof line - len, "+%u", unsigned(h.openCount - shown));
}
} // namespace

bool progress(Panel &screen, const Report &r, unsigned seconds) {
    char time[32], ping[40] = "Gateway sem leitura", count[32], bar[21];
    const auto &d = r.diagnostics;
    const int dbm = d.signal[seconds < signalSlots ? seconds : signalSlots - 1];
    if (dbm) std::snprintf(time, sizeof time, "%u / 60 s    %d dBm", seconds, dbm);
    else std::snprintf(time, sizeof time, "%u / 60 s", seconds);
    const LinkStats s = d.stats();
    if (s.rtt.count)
        std::snprintf(ping, sizeof ping, "GW %u/%u  Média %d ms", s.rtt.count, s.completed, s.rtt.mean());
    else if (s.completed) std::snprintf(ping, sizeof ping, "GW 0/%u sem resposta", s.completed);
    else if (d.gateway == Gateway::started) std::snprintf(ping, sizeof ping, "Aguardando gateway");
    fillBar(bar, seconds, 60);
    countLine(count, r);
    return screen.draw(time, bar, count, ping);
}

bool scanIpProgress(Panel &screen, const ScanReport &s) {
    char bar[21], probed[32], hosts[32];
    fillBar(bar, s.ipsProbed, s.subnet.targetCount);
    std::snprintf(probed, sizeof probed, "%u / %u IPs",
                  unsigned(s.ipsProbed), unsigned(s.subnet.targetCount));
    if (s.extraHosts) std::snprintf(hosts, sizeof hosts, "Hosts 64+ (parcial)");
    else std::snprintf(hosts, sizeof hosts, "Hosts ativos %u", unsigned(s.hostCount));
    return screen.draw("Varrendo sub-rede", bar, probed, hosts);
}

bool scanPortProgress(Panel &screen, const ScanReport &s, size_t hostIndex) {
    char title[32] = "Varrendo portas TCP", bar[21], step[32], open[32];
    if (hostIndex < s.hostCount) {
        char ip[16];
        formatIpv4(s.hosts[hostIndex].ip, ip);
        std::snprintf(title, sizeof title, "Portas %s", ip);
    }
    const uint32_t totalTcp = uint32_t(s.hostCount) * uint32_t(s.configuredPortCount);
    fillBar(bar, s.tcpProbes, totalTcp);
    const unsigned shown = hostIndex < s.hostCount ? unsigned(hostIndex + 1) : unsigned(s.hostCount);
    std::snprintf(step, sizeof step, "Host %u/%u  %u portas",
                  shown, unsigned(s.hostCount), unsigned(s.configuredPortCount));
    std::snprintf(open, sizeof open, "Portas abertas %u", unsigned(s.openPortTotal));
    return screen.draw(title, bar, step, open);
}

bool summary(Panel &screen, const Report &r) {
    char signal[24] = "RSSI desconhecido", count[32];
    if (r.wifi.rssi) std::snprintf(signal, sizeof signal, "RSSI %d dBm", r.wifi.rssi);
    countLine(count, r);
    const char *status = "Janela concluída";
    if (r.end != End::complete) {
        status = "Coleta incompleta";
        if (!r.total) std::snprintf(count, sizeof count, "Sem medição válida");
    } else if (!r.total) status = "Sem anúncios em 60 s";
    return screen.draw(r.wifi.protection, signal, count, status);
}

bool linkSummary(Panel &screen, const Report &r) {
    const LinkStats s = r.diagnostics.stats();
    char replies[48] = "Gateway sem medição", loss[40] = "", rtt[48] = "";
    char signal[48] = "RSSI sem medição";
    if (s.signal.count)
        std::snprintf(signal, sizeof signal, "RSSI %d a %d dBm", s.signal.low, s.signal.high);
    if (r.diagnostics.gateway == Gateway::absent) std::snprintf(replies, sizeof replies, "Sem gateway local");
    if (r.diagnostics.gateway == Gateway::failed) std::snprintf(replies, sizeof replies, "Falha ao iniciar ICMP");
    if (s.completed) {
        std::snprintf(replies, sizeof replies, "Gateway %u/%u respostas", s.rtt.count, s.completed);
        const unsigned pct = s.lossTenths();
        std::snprintf(loss, sizeof loss, "Perda %u,%u%%%s", pct / 10, pct % 10,
                      s.completed == echoSlots ? "" : " (parcial)");
        if (s.rtt.count) std::snprintf(rtt, sizeof rtt, "RTT médio %d ms", s.rtt.mean());
        else std::snprintf(rtt, sizeof rtt, "Sem resposta ICMP");
    }
    return screen.draw(replies, loss, rtt, signal);
}

bool scanSummary(Panel &screen, const Report &r) {
    const auto &s = r.scan;
    if (s.state == ScanState::disabled)
        return screen.draw("Varredura inativa", "Desativada na config", "", "");
    if (s.state == ScanState::invalidNet)
        return screen.draw("Varredura bloqueada", "Sub-rede inválida", "", "");
    if (!s.attempted())
        return screen.draw("Varredura pendente", "Sem conexão ativa", "", "");

    const char *title = s.state != ScanState::complete ? "Varredura incompleta" :
                        s.subnet.truncated ? "Varredura (/24 local)" : "Varredura concluída";
    char hosts[32], ports[32], detail[32];
    if (s.extraHosts)
        std::snprintf(hosts, sizeof hosts, "IPs %u  Ativos 64+", unsigned(s.ipsProbed));
    else
        std::snprintf(hosts, sizeof hosts, "IPs %u  Ativos %u",
                      unsigned(s.ipsProbed), unsigned(s.hostCount));
    std::snprintf(ports, sizeof ports, "Portas abertas %u", unsigned(s.openPortTotal));
    const unsigned tenths = unsigned((s.durationMs + 50u) / 100u);
    std::snprintf(detail, sizeof detail, "%u portas  %u,%u s",
                  unsigned(s.configuredPortCount), tenths / 10u, tenths % 10u);
    return screen.draw(title, hosts, ports, detail);
}

bool scanHostsSummary(Panel &screen, const Report &r) {
    const auto &s = r.scan;
    if (!s.attempted() || !s.hostCount) return true;

    size_t order[4]{};
    size_t picked = 0;
    const size_t maxDirect = (s.hostCount > 4 || s.extraHosts) ? 3 : s.hostCount;
    for (size_t i = 0; i < s.hostCount && picked < maxDirect; ++i)
        if (s.hosts[i].openCount) order[picked++] = i;
    for (size_t i = 0; i < s.hostCount && picked < maxDirect; ++i)
        if (!s.hosts[i].openCount) order[picked++] = i;

    char rows[4][32]{"", "", "", ""};
    for (size_t i = 0; i < picked; ++i) formatHostLine(rows[i], s.hosts[order[i]]);
    if (s.hostCount > 4 || s.extraHosts) {
        const unsigned rest = unsigned(s.hostCount - picked);
        std::snprintf(rows[3], sizeof rows[3], "+%u%s hosts no JSON",
                      rest, s.extraHosts ? "+" : "");
    }
    return screen.draw(rows[0], rows[1], rows[2], rows[3]);
}

const char *offer(Panel &panel, bool display, const Report &report, const Mail &mail) {
    if (!fits(report)) return "Erro ao gerar JSON";
    if (!display || !panel.healthy()) return "Sem display. Envio bloqueado";
    if (!panel.cancelHint()) return "Sem botão. Envio bloqueado";
    if (!mail.ready()) return "Configuração SMTP pendente";
    if (!online()) return "Sem Wi-Fi para envio";
    if (!panel.draw("Enviar JSON para", mail.recipient, panel.cancelHint(), "Segure 2 s para sim"))
        return "Falha no display";

    Consent consent;
    const uint32_t start = nowMs();
    while (online()) {
        switch (consent.poll(nowMs() - start, panel.key(), panel.healthy())) {
            case Decision::cancelled: return "Envio cancelado";
            case Decision::expired: return "Tempo esgotado";
            case Decision::blocked: return "Envio bloqueado";
            case Decision::approved:
                if (!panel.draw("Envio autorizado", "Validando conexão", "", ""))
                    return "Falha no display";
                return submit(mail, report, panel);
            case Decision::waiting: pauseMs(10); break;
        }
    }
    return "Wi-Fi desconectado";
}
} // namespace ng
