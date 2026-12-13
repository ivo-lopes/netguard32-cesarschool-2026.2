#pragma once
#include "netguard.hpp"

namespace ng {
// Contrato síncrono. As linhas só são válidas até o retorno de draw().
// O adaptador deve falhar se não puder mostrar o destinatário integralmente.
struct Panel {
    virtual bool begin() = 0;
    virtual bool draw(const char *a, const char *b, const char *c, const char *d) = 0;
    virtual bool healthy() = 0;
    virtual const char *cancelHint() = 0; // nullptr se não houver botão utilizável
    virtual Key key() = 0;
};
Panel &board();
bool progress(Panel &screen, const Report &r, unsigned seconds);
bool scanIpProgress(Panel &screen, const ScanReport &s);
bool scanPortProgress(Panel &screen, const ScanReport &s, size_t hostIndex);
bool summary(Panel &screen, const Report &r);
bool linkSummary(Panel &screen, const Report &r);
bool scanSummary(Panel &screen, const Report &r);
bool scanHostsSummary(Panel &screen, const Report &r);
} // namespace ng
