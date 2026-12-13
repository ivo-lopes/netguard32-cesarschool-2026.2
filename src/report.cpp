#include "mail.hpp"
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
        if (!o.messages || o.first > o.last || o.last > r.duration) return false;
        total += o.messages;
        const unsigned span = o.last - o.first;
        const unsigned gaps = o.messages - 1;
        const char *categories[] = {"", "\"impressao\"", "\"midia\"", "\"impressao\",\"midia\""};
        if (o.categories > 3 || !out.format(
            "%s{\"id\":\"D%03u\",\"fonte\":\"mDNS/DNS-SD\",\"categorias_anunciadas\":[%s],"
            "\"mensagens_validas\":%u,\"bytes_mdns\":%llu,\"primeira_observacao_ms\":%u,"
            "\"ultima_observacao_ms\":%u,\"intervalo_observado_ms\":%u,"
            "\"tempo_desde_ultima_ms\":%u,\"intervalo_medio_ms\":",
            i ? "," : "", unsigned(i + 1), categories[o.categories], unsigned(o.messages),
            static_cast<unsigned long long>(o.bytes), unsigned(o.first), unsigned(o.last),
            span, unsigned(r.duration - o.last))) return false;
        if (!(gaps ? out.format("%u}", (span + gaps / 2) / gaps) : out.text("null}"))) return false;
    }
    if (total != r.total || !out.text("],\"avisos\":[")) return false;
    const char *warning = nullptr;
    if (r.end == End::noReceiver) warning = "Receptor indisponível desde o início";
    if (r.end == End::receiverLost) warning = "Falha no receptor";
    if (r.end == End::wifiLost || r.end == End::wifiBeforeStart) warning = "Conexão Wi-Fi perdida";
    if (warning && !out.format("\"%s\"", warning)) return false;
    if (r.unassigned && !out.format("%s\"Limite de 64 origens excedido. Contagem parcial.\"",
                                    warning ? "," : "")) return false;
    return out.text("],\"cobertura\":\"A lista inclui somente origens de anúncios mDNS/DNS-SD. "
                    "O teste do gateway mede respostas ICMP da conexão local. "
                    "Total de clientes desconhecido. Uma origem pode representar vários equipamentos. "
                    "Categorias e tempos descrevem anúncios, sem indicar presença atual.\"}");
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
} // namespace ng
