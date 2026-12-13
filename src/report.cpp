#include "platform.hpp"
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace ng {
bool Sink::text(const char *s) { return write(s, std::strlen(s)); }

bool Sink::format(const char *fmt, ...) {
    char buffer[384];
    va_list args;
    va_start(args, fmt);
    const int n = std::vsnprintf(buffer, sizeof buffer, fmt, args);
    va_end(args);
    return n >= 0 && size_t(n) < sizeof buffer && write(buffer, n);
}

namespace {
bool number(Sink &out, bool available, int value) {
    return available ? out.format("%d", value) : out.text("null");
}

bool range(Sink &out, const Range &r) {
    return !r.count ? out.text("null") :
        out.format("{\"min\":%d,\"media\":%d,\"max\":%d}", r.low, r.mean(), r.high);
}

bool emitWarning(Sink &out, bool &any, const char *msg) {
    if (!msg) return true;
    if (!out.format("%s\"%s\"", any ? "," : "", msg)) return false;
    any = true;
    return true;
}

bool diagnostics(const Report &r, Sink &out) {
    const auto &d = r.diagnostics;
    const LinkStats s = d.stats();
    const unsigned slots = (r.duration + 999) / 1000;
    if (slots > signalSlots || !out.text(",\"diagnostico\":{\"sinal\":{\"amostras\":") ||
        !number(out, r.available(), s.signal.count) ||
        !out.text(",\"rssi_dbm\":") || !range(out, s.signal) ||
        !out.text(",\"amplitude_db\":") ||
        !number(out, s.signal.count, s.signal.high - s.signal.low) ||
        !out.text(",\"serie_por_segundo_dbm\":[")) return false;
    for (unsigned i = 0; i < slots; ++i) {
        if ((i && !out.text(",")) || !number(out, d.signal[i], d.signal[i])) return false;
    }
    const char *status = "nao_iniciado";
    if (d.gateway == Gateway::absent) status = "sem_gateway_local";
    if (d.gateway == Gateway::failed) status = "falha_ao_iniciar";
    if (d.gateway == Gateway::started)
        status = !s.completed ? "sem_medicao" : s.completed < echoSlots ? "parcial" : "concluido";
    if (!out.format("]},\"gateway\":{\"metodo\":\"ICMP Echo\",\"estado\":\"%s\","
                    "\"periodo_ms\":%u,\"timeout_ms\":%u,\"tentativas_concluidas\":",
                    status, echoPeriod, echoTimeout) ||
        !number(out, s.completed, s.completed) ||
        !out.text(",\"respostas\":") || !number(out, s.completed, s.rtt.count) ||
        !out.text(",\"sem_resposta\":") || !number(out, s.completed, s.missed()) ||
        !out.text(",\"maior_sequencia_sem_resposta\":") ||
        !number(out, s.completed, s.longestLoss) || !out.text(",\"perda_pct\":")) return false;
    const unsigned loss = s.lossTenths();
    if (!(s.completed ? out.format("%u.%u", loss / 10, loss % 10) : out.text("null")) ||
        !out.text(",\"rtt_ms\":") || !range(out, s.rtt) ||
        !out.text(",\"variacao_media_absoluta_ms\":") ||
        !number(out, s.variation.count, s.variation.mean()) ||
        !out.text(",\"resultados\":[")) return false;
    // Uma tentativa não finalizada fica ausente. Timeout tem RTT nulo.
    bool first = true;
    for (unsigned i = 0; i < echoSlots; ++i) {
        const int value = d.echoes[i];
        if (!value) continue;
        if (!out.format("%s{\"seq\":%u,\"rtt_ms\":", first ? "" : ",", i + 1) ||
            !number(out, value > 0, value - 1) || !out.text("}")) return false;
        first = false;
    }
    return out.text("]}}");
}

bool scanSection(const Report &r, Sink &out) {
    const auto &s = r.scan;
    if (s.state == ScanState::running || s.hostCount > scanCapacity ||
        s.configuredPortCount > maxScanPorts) return false;
    if (!s.attempted() && (s.hostCount || s.openPortTotal)) return false;

    const char *state = "nao_iniciada";
    if (s.state == ScanState::disabled) state = "desativada";
    else if (s.state == ScanState::invalidNet) state = "subrede_invalida";
    else if (s.state == ScanState::interrupted) state = "parcial";
    else if (s.state == ScanState::complete) state = "concluida";

    if (!out.format(",\"varredura\":{\"estado\":\"%s\","
                    "\"metodo\":\"ICMP Echo, ARP e TCP connect\",\"subrede\":", state))
        return false;

    if (!s.subnet.valid) {
        if (!out.text("null")) return false;
    } else {
        char selfIp[16], maskIp[16], firstIp[16], lastIp[16];
        formatIpv4(s.subnet.self, selfIp);
        formatIpv4(s.subnet.mask, maskIp);
        formatIpv4(s.subnet.firstIp, firstIp);
        formatIpv4(s.subnet.lastIp, lastIp);
        if (!out.format("{\"estacao_ipv4\":\"%s\",\"mascara_ipv4\":\"%s\",\"gateway_ipv4\":",
                        selfIp, maskIp)) return false;
        if (s.subnet.gateway) {
            char gwIp[16];
            formatIpv4(s.subnet.gateway, gwIp);
            if (!out.format("\"%s\"", gwIp)) return false;
        } else if (!out.text("null")) return false;
        if (!out.format(",\"inicio_ipv4\":\"%s\",\"fim_ipv4\":\"%s\","
                        "\"ips_candidatos\":%u,\"truncada\":%s}",
                        firstIp, lastIp, unsigned(s.subnet.targetCount),
                        s.subnet.truncated ? "true" : "false")) return false;
    }

    if (!out.text(",\"portas_monitoradas\":[")) return false;
    for (uint8_t i = 0; i < s.configuredPortCount; ++i) {
        if (!s.configuredPorts[i] || (i && s.configuredPorts[i - 1] >= s.configuredPorts[i]))
            return false;
        if (!out.format("%s%u", i ? "," : "", unsigned(s.configuredPorts[i]))) return false;
    }

    if (!s.attempted()) {
        return out.text("],\"duracao_ms\":null,\"ips_varridos\":null,"
                        "\"conexoes_tcp_testadas\":null,\"hosts_ativos\":null,"
                        "\"hosts_sem_registro\":null,\"limite_hosts_excedido\":null,"
                        "\"total_portas_abertas\":null,\"hosts\":[]}");
    }

    if (!out.format("],\"duracao_ms\":%u,\"ips_varridos\":%u,\"conexoes_tcp_testadas\":%u,"
                    "\"hosts_ativos\":%u,\"hosts_sem_registro\":%u,"
                    "\"limite_hosts_excedido\":%s,\"total_portas_abertas\":%u,\"hosts\":[",
                    unsigned(s.durationMs), unsigned(s.ipsProbed), unsigned(s.tcpProbes),
                    unsigned(s.hostCount), unsigned(s.extraHosts),
                    s.extraHosts ? "true" : "false", unsigned(s.openPortTotal)))
        return false;

    uint32_t openSum = 0;
    for (size_t i = 0; i < s.hostCount; ++i) {
        const ScannedHost &h = s.hosts[i];
        if (!h.ip || (i && s.hosts[i - 1].ip >= h.ip) || !h.discovery ||
            (h.discovery & ~(viaIcmp | viaArp | viaTcp | viaMdns)) ||
            h.openCount > maxScanPorts)
            return false;
        openSum += h.openCount;

        char hostIp[16];
        formatIpv4(h.ip, hostIp);
        if (!out.format("%s{\"ipv4\":\"%s\",\"descoberta\":[", i ? "," : "", hostIp))
            return false;

        bool anyWay = false;
        const struct { uint8_t bit; const char *label; } ways[] = {
            {viaIcmp, "icmp"}, {viaArp, "arp"}, {viaTcp, "tcp"}, {viaMdns, "mdns"}
        };
        for (const auto &w : ways) {
            if ((h.discovery & w.bit) && !emitWarning(out, anyWay, w.label)) return false;
        }
        if (!out.text("],\"rtt_ms\":") || !number(out, h.rttMs >= 0, h.rttMs) ||
            !out.text(",\"portas_abertas\":[")) return false;
        for (uint8_t j = 0; j < h.openCount; ++j) {
            if (!h.openPorts[j] || (j && h.openPorts[j - 1] >= h.openPorts[j])) return false;
            if (!out.format("%s%u", j ? "," : "", unsigned(h.openPorts[j]))) return false;
        }
        if (!out.text("],\"servicos\":[")) return false;
        for (uint8_t j = 0; j < h.openCount; ++j) {
            if (!out.format("%s\"%s\"", j ? "," : "", portService(h.openPorts[j]))) return false;
        }
        if (!out.text("]}")) return false;
    }
    return openSum == s.openPortTotal && out.text("]}");
}
} // namespace

bool json(const Report &r, Sink &out) {
    if (r.end == End::running || r.count > capacity) return false;
    if (!out.text("{\"projeto\":\"NetGuard32\",\"duracao_s\":")) return false;
    if (!r.available()) {
        if (!out.text("null")) return false;
    } else if (!out.format("%u.%03u", unsigned(r.duration / 1000),
                           unsigned(r.duration % 1000))) return false;
    if (!out.format(",\"wifi\":{\"protecao\":\"%s\",\"canal\":", r.wifi.protection)) return false;
    if (!(r.wifi.channel ? out.format("%d", r.wifi.channel) : out.text("null"))) return false;
    if (!out.text(",\"rssi_dbm\":") ||
        !(r.wifi.rssi ? out.format("%d", r.wifi.rssi) : out.text("null"))) return false;

    if (!out.format(",\"modo_fisico\":\"%s\",\"tempo_ate_ipv4_ms\":", r.wifi.phy) ||
        !number(out, r.wifi.connectMs, r.wifi.connectMs) || !out.text("}") ||
        !diagnostics(r, out) ||
        !out.text(",\"observacao\":{\"fonte\":\"mDNS/DNS-SD\",")) return false;
    if (!r.available()) {
        if (!out.text("\"mensagens_validas\":null,\"origens_registradas\":null,"
                      "\"mensagens_sem_registro\":null,\"limite_excedido\":null,")) return false;
    } else if (!out.format("\"mensagens_validas\":%u,\"origens_registradas\":%u,"
                           "\"mensagens_sem_registro\":%u,\"limite_excedido\":%s,",
                           unsigned(r.total), unsigned(r.count), unsigned(r.unassigned),
                           r.unassigned ? "true" : "false")) return false;
    if (!out.format("\"janela_concluida\":%s},\"dispositivos\":[",
                    r.end == End::complete ? "true" : "false")) return false;

    uint64_t total = r.unassigned;
    for (size_t i = 0; i < r.count; ++i) {
        const Origin &o = r.origins[i];
        if (!o.ip || !o.messages || o.first > o.last || o.last > r.duration) return false;
        total += o.messages;
        const unsigned span = o.last - o.first;
        const unsigned gaps = o.messages - 1;
        char originIp[16];
        formatIpv4(o.ip, originIp);
        const char *categories[] = {"", "\"impressao\"", "\"midia\"", "\"impressao\",\"midia\""};
        if (o.categories > 3 || !out.format(
            "%s{\"id\":\"D%03u\",\"ipv4\":\"%s\",\"fonte\":\"mDNS/DNS-SD\","
            "\"categorias_anunciadas\":[%s],\"mensagens_validas\":%u,\"bytes_mdns\":%llu,"
            "\"primeira_observacao_ms\":%u,\"ultima_observacao_ms\":%u,"
            "\"intervalo_observado_ms\":%u,\"tempo_desde_ultima_ms\":%u,\"intervalo_medio_ms\":",
            i ? "," : "", unsigned(i + 1), originIp, categories[o.categories], unsigned(o.messages),
            static_cast<unsigned long long>(o.bytes), unsigned(o.first), unsigned(o.last),
            span, unsigned(r.duration - o.last))) return false;
        if (!(gaps ? out.format("%u}", (span + gaps / 2) / gaps) : out.text("null}"))) return false;
    }
    if (total != r.total || !out.text("]") || !scanSection(r, out) || !out.text(",\"avisos\":["))
        return false;

    bool anyWarning = false;
    const char *warning = nullptr;
    if (r.end == End::noReceiver) warning = "Receptor indisponível desde o início";
    if (r.end == End::receiverLost) warning = "Falha no receptor";
    if (r.end == End::wifiLost || r.end == End::wifiBeforeStart) warning = "Conexão Wi-Fi perdida";
    if (!emitWarning(out, anyWarning, warning)) return false;
    if (r.unassigned &&
        !emitWarning(out, anyWarning, "Limite de 64 origens excedido. Contagem parcial."))
        return false;
    if (r.scan.state == ScanState::interrupted &&
        !emitWarning(out, anyWarning, "Varredura de IPs e portas interrompida."))
        return false;
    if (r.scan.attempted() && r.scan.subnet.truncated &&
        !emitWarning(out, anyWarning, "Sub-rede ampla limitada a até 254 IPs na varredura."))
        return false;
    if (r.scan.extraHosts &&
        !emitWarning(out, anyWarning, "Limite de 64 hosts ativos excedido na varredura."))
        return false;

    return out.text("],\"cobertura\":\"Dispositivos lista origens passivas mDNS/DNS-SD. "
                    "O diagnóstico mede sinal e respostas ICMP do gateway. "
                    "Varredura sonda IPs da sub-rede local por ICMP Echo e ARP e testa portas TCP "
                    "configuradas nos hosts ativos. Equipamentos com firewall silencioso ou "
                    "isolamento entre clientes podem omitir respostas.\"}");
}

bool fits(const Report &report, size_t limit) {
    struct Counter : Sink {
        size_t left;
        bool write(const char *, size_t n) override {
            if (n > left) return false;
            left -= n;
            return true;
        }
    } counter;
    counter.left = limit;
    return json(report, counter);
}

void printScanSummary(const Report &r) {
    if (r.count) {
        std::printf("Origens mDNS/DNS-SD (%u):\n", unsigned(r.count));
        for (size_t i = 0; i < r.count; ++i) {
            const Origin &o = r.origins[i];
            char ip[16];
            formatIpv4(o.ip, ip);
            const char *cat = o.categories == 3 ? "impressao,midia" :
                              o.categories == 1 ? "impressao" :
                              o.categories == 2 ? "midia" : "sem_categoria";
            std::printf("  D%03u  %s  %u msg  %llu B  [%s]\n",
                        unsigned(i + 1), ip, unsigned(o.messages),
                        static_cast<unsigned long long>(o.bytes), cat);
        }
    }
    const auto &s = r.scan;
    if (s.state == ScanState::disabled) {
        std::puts("Varredura ativa desativada na configuração");
        return;
    }
    if (s.state == ScanState::invalidNet) {
        std::puts("Varredura ativa indisponível: sub-rede inválida");
        return;
    }
    if (!s.attempted()) {
        std::puts("Varredura ativa não iniciada");
        return;
    }
    char firstIp[16], lastIp[16];
    formatIpv4(s.subnet.firstIp, firstIp);
    formatIpv4(s.subnet.lastIp, lastIp);
    std::printf("Varredura %s (%s-%s%s): %u/%u IPs, %u hosts ativos%s, %u portas abertas em %u.%03u s\n",
                s.state == ScanState::complete ? "concluída" : "incompleta",
                firstIp, lastIp, s.subnet.truncated ? ", /24 local" : "",
                unsigned(s.ipsProbed), unsigned(s.subnet.targetCount),
                unsigned(s.hostCount), s.extraHosts ? "+" : "",
                unsigned(s.openPortTotal),
                unsigned(s.durationMs / 1000u), unsigned(s.durationMs % 1000u));
    for (size_t i = 0; i < s.hostCount; ++i) {
        const ScannedHost &h = s.hosts[i];
        char ip[16], ways[32] = "";
        formatIpv4(h.ip, ip);
        const struct { uint8_t bit; const char *label; } tags[] = {
            {viaIcmp, "icmp"}, {viaArp, "arp"}, {viaTcp, "tcp"}, {viaMdns, "mdns"}
        };
        size_t wlen = 0;
        for (const auto &t : tags) {
            if (h.discovery & t.bit) {
                const int n = std::snprintf(ways + wlen, sizeof ways - wlen, "%s%s",
                                            wlen ? "," : "", t.label);
                if (n > 0) wlen += size_t(n);
            }
        }
        if (h.rttMs >= 0) std::printf("  %s [%s] RTT %d ms - ", ip, ways, int(h.rttMs));
        else std::printf("  %s [%s] - ", ip, ways);
        if (!h.openCount) {
            std::puts("sem portas TCP abertas monitoradas");
        } else {
            std::printf("portas abertas:");
            for (uint8_t j = 0; j < h.openCount; ++j)
                std::printf("%s %u/%s", j ? "," : "",
                            unsigned(h.openPorts[j]), portService(h.openPorts[j]));
            std::putchar('\n');
        }
    }
}
} // namespace ng
