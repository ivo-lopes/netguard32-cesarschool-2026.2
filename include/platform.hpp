#pragma once
#include "mail.hpp"
#include "panel.hpp"

namespace ng {
struct LocalNet {
    uint32_t self = 0, mask = 0, gateway = 0; // IPv4 em ordem do host
};

uint32_t nowMs();
void pauseMs(unsigned ms);
bool online();
void stopStation();
bool localNetwork(LocalNet &out);
bool arpResolved(uint32_t hostOrderIp);
const char *offer(Panel &panel, bool display, const Report &report, const Mail &mail);
const char *connectStation(const char *ssid, const char *password, Wifi &wifi);
bool showStation(Panel &panel, const char *ssid, const Wifi &wifi);
void observe(Observation &session, Panel &panel, bool &display);
void scanNetwork(Observation &session, const ScanConfig &cfg, Panel &panel, bool &display);
void printScanSummary(const Report &report);
const char *submit(const Mail &mail, const Report &report, Panel &panel);
} // namespace ng
