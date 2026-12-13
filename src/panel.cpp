#include "platform.hpp"
#include <cstdio>

namespace ng {
namespace {
void countLine(char (&line)[32], const Report &r) {
    if (!r.available()) std::snprintf(line, sizeof line, "Origens indisponíveis");
    else if (r.unassigned) std::snprintf(line, sizeof line, "Origens 64+ (parcial)");
    else std::snprintf(line, sizeof line, "Origens %u", unsigned(r.count));
}
}

bool progress(Panel &screen, const Report &r, unsigned seconds) {
    char time[32], ping[40] = "Gateway sem leitura", count[32], bar[] = "[..................]";
    const auto &d = r.diagnostics;
    const int dbm = d.signal[seconds < signalSlots ? seconds : signalSlots - 1];
    if (dbm) std::snprintf(time, sizeof time, "%u / 60 s    %d dBm", seconds, dbm);
    else std::snprintf(time, sizeof time, "%u / 60 s", seconds);
    const LinkStats s = d.stats();
    if (s.rtt.count)
        std::snprintf(ping, sizeof ping, "GW %u/%u  Média %d ms", s.rtt.count, s.completed, s.rtt.mean());
    else if (s.completed) std::snprintf(ping, sizeof ping, "GW 0/%u sem resposta", s.completed);
    else if (d.gateway == Gateway::started) std::snprintf(ping, sizeof ping, "Aguardando gateway");
    for (unsigned i = 1; i <= 18 && i * 60 <= seconds * 18; ++i) bar[i] = '#';
    countLine(count, r);
    return screen.draw(time, bar, count, ping);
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
