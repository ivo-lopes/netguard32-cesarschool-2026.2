#include "platform.hpp"
#if __has_include("config.local.hpp")
#include "config.local.hpp"
#else
#include "config.example.hpp"
#endif
#include <cstdio>

namespace config {
using namespace ng::defaults;
}

namespace ng {
namespace {
const char *cycle(Panel &panel) {
    bool display = panel.begin();
    if (!display) std::puts("Display e botões não validados. Envio bloqueado.");
    std::puts("NetGuard32 - Conectando ao Wi-Fi");
    display = display && panel.draw("NetGuard32", "Conectando ao Wi-Fi", "", "");
    Wifi wifi;
    const char *error = connectStation(config::ssid, config::password, wifi);
    if (error) return error;
    std::puts("Wi-Fi conectado");
    display = display && showStation(panel, config::ssid, wifi);

    Observation session(wifi);
    observe(session, panel, display);
    const Report &report = session.report();
    if (report.end != End::complete) std::puts("Coleta incompleta");
    else if (!report.total) std::puts("Sem anúncios em 60 s");
    else std::puts("Janela concluída");

    scanNetwork(session, config::scan, panel, display);
    printScanSummary(report);
    if (!config::mail.ready()) std::puts("Configuração SMTP pendente");

    display = display && summary(panel, report);
    if (display) pauseMs(5000);
    if (report.available() && display) {
        display = linkSummary(panel, report);
        if (display) pauseMs(5000);
    }
    if (display) {
        display = scanSummary(panel, report);
        if (display) pauseMs(5000);
    }
    if (report.scan.attempted() && report.scan.hostCount && display) {
        display = scanHostsSummary(panel, report);
        if (display) pauseMs(5000);
    }
    return offer(panel, display, report, config::mail);
}
} // namespace
} // namespace ng

extern "C" void app_main() {
    ng::Panel &panel = ng::board();
    const char *result = ng::cycle(panel);
    ng::stopStation();
    std::puts(result);
    if (panel.healthy()) panel.draw("NetGuard32", result, "", "Reinicie para coletar");
    // O retorno finaliza a tarefa. Nenhum agendamento ou nova tentativa.
}
