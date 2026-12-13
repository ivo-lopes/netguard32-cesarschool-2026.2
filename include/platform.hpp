#pragma once
#include "mail.hpp"
#include "panel.hpp"

namespace ng {
uint32_t nowMs();
void pauseMs(unsigned ms);
bool online();
void stopStation();
const char *offer(Panel &panel, bool display, const Report &report, const Mail &mail);
const char *connectStation(const char *ssid, const char *password, Wifi &wifi);
bool showStation(Panel &panel, const char *ssid, const Wifi &wifi);
void observe(Observation &session, Panel &panel, bool &display);
const char *submit(const Mail &mail, const Report &report, Panel &panel);
} // namespace ng
