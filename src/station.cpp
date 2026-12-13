#include "platform.hpp"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/etharp.h"
#include "lwip/sockets.h"
#include "lwip/tcpip.h"
#include "ping/ping_sock.h"
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>

namespace ng {
namespace {
esp_netif_t *station;
esp_netif_ip_info_t ip;
std::atomic<int> link{0}; // aguardando = 0, IPv4 recebido = -1, motivo da queda > 0

void event(void *, esp_event_base_t base, int32_t id, void *data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const int reason = static_cast<wifi_event_sta_disconnected_t *>(data)->reason;
        link = reason ? reason : 1;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        int waiting = 0;
        link.compare_exchange_strong(waiting, -1);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        link = 1;
    }
}

const char *protection(wifi_auth_mode_t auth) {
    switch (auth) {
        case WIFI_AUTH_OPEN: return "Aberta";
        case WIFI_AUTH_WEP: return "WEP";
        case WIFI_AUTH_WPA_PSK: return "WPA";
        case WIFI_AUTH_WPA2_PSK: return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2";
        case WIFI_AUTH_WPA3_PSK: return "WPA3";
        case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/WPA3";
        case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2 Enterprise";
        case WIFI_AUTH_WPA3_ENTERPRISE: return "WPA3 Enterprise";
        case WIFI_AUTH_OWE: return "OWE";
        default: return "Desconhecido";
    }
}

const char *phyMode() {
    wifi_phy_mode_t mode;
    if (esp_wifi_sta_get_negotiated_phymode(&mode) == ESP_OK) {
        switch (mode) {
            case WIFI_PHY_MODE_11B: return "802.11b";
            case WIFI_PHY_MODE_11G: return "802.11g";
            case WIFI_PHY_MODE_HT20: return "802.11n HT20";
            case WIFI_PHY_MODE_HT40: return "802.11n HT40";
            default: break;
        }
    }
    return "Desconhecido";
}

// A tarefa ICMP pode encerrar depois de observe(). Nunca lhe passamos a pilha
// da coleta nem o relatório. A placa só executa uma janela por inicialização.
std::atomic<int> echoResults[echoSlots]{};
uint32_t echoStart;

void echoResult(esp_ping_handle_t h, bool success) {
    static uint32_t previousSent = 0; // lido e escrito só pela tarefa ICMP
    uint16_t sequence = 0;
    uint32_t sent = 0;
    if (nowMs() - echoStart >= windowMs || !online() ||
        esp_ping_get_profile(h, ESP_PING_PROF_SEQNO, &sequence, sizeof sequence) != ESP_OK ||
        esp_ping_get_profile(h, ESP_PING_PROF_REQUEST, &sent, sizeof sent) != ESP_OK ||
        !sequence || sequence > echoSlots || sent <= previousSent) return;
    previousSent = sent;
    int result = -1;
    if (success) {
        ip_addr_t from{};
        uint32_t rtt = 0;
        if (esp_ping_get_profile(h, ESP_PING_PROF_IPADDR, &from, sizeof from) != ESP_OK ||
            esp_ping_get_profile(h, ESP_PING_PROF_TIMEGAP, &rtt, sizeof rtt) != ESP_OK) return;
        if (IP_IS_V4(&from) && ip4_addr_get_u32(ip_2_ip4(&from)) == ip.gw.addr && rtt <= echoTimeout)
            result = int(rtt) + 1;
    }
    echoResults[sequence - 1] = result;
}

Gateway startGatewayTest(esp_ping_handle_t &handle, uint32_t start) {
    const uint32_t gw = ntohl(ip.gw.addr), mask = ntohl(ip.netmask.addr);
    const uint32_t self = ntohl(ip.ip.addr);
    if (!mask || !gw || gw == self || (gw >> 24) == 127 || (gw >> 24) == 0 ||
        (gw >> 24) >= 224 || (gw & mask) != (self & mask) ||
        (gw & ~mask) == 0 || (gw & ~mask) == ~mask) return Gateway::absent;
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    ip_addr_set_ip4_u32(&cfg.target_addr, ip.gw.addr);
    cfg.ttl = 1;
    cfg.count = echoSlots;
    cfg.interval_ms = echoPeriod;
    cfg.timeout_ms = echoTimeout;
    esp_ping_callbacks_t callbacks{};
    callbacks.on_ping_success = [](esp_ping_handle_t h, void *) { echoResult(h, true); };
    callbacks.on_ping_timeout = [](esp_ping_handle_t h, void *) { echoResult(h, false); };
    echoStart = start;
    if (esp_ping_new_session(&cfg, &callbacks, &handle) != ESP_OK) return Gateway::failed;
    if (esp_ping_start(handle) == ESP_OK) return Gateway::started;
    esp_ping_delete_session(handle);
    handle = nullptr;
    return Gateway::failed;
}

void updateGateway(Observation &session) {
    for (unsigned i = 0; i < echoSlots; ++i) {
        const int sample = echoResults[i].load();
        if (sample) session.recordEcho(i, sample);
    }
}

bool listenMulticast(int fd) {
    if (fd < 0) return false;
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_port = htons(mdnsPort);
    ip_mreq group{};
    group.imr_multiaddr.s_addr = htonl(multicast);
    group.imr_interface.s_addr = ip.ip.addr;
    const int enabled = 1;
    const timeval timeout{0, 100000};
    return setsockopt(fd, IPPROTO_IP, IP_PKTINFO, &enabled, sizeof enabled) == 0 &&
           setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) == 0 &&
           bind(fd, reinterpret_cast<sockaddr *>(&local), sizeof local) == 0 &&
           setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &group, sizeof group) == 0;
}

bool readPacket(int fd, Observation &session, uint32_t start) {
    static uint8_t bytes[maxPacket];
    alignas(cmsghdr) unsigned char control[CMSG_SPACE(sizeof(in_pktinfo))]{};
    sockaddr_in sender{};
    iovec part{bytes, sizeof bytes};
    msghdr message{};
    message.msg_name = &sender;
    message.msg_namelen = sizeof sender;
    message.msg_iov = &part;
    message.msg_iovlen = 1;
    message.msg_control = control;
    message.msg_controllen = sizeof control;
    const int n = recvmsg(fd, &message, 0);
    if (n < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;

    const auto *header = CMSG_FIRSTHDR(&message);
    const bool validInfo = header && !(message.msg_flags & MSG_CTRUNC) &&
        header->cmsg_level == IPPROTO_IP && header->cmsg_type == IP_PKTINFO &&
        header->cmsg_len == CMSG_LEN(sizeof(in_pktinfo));
    if (validInfo && !(message.msg_flags & MSG_TRUNC) && online()) {
        const auto *info = reinterpret_cast<const in_pktinfo *>(CMSG_DATA(header));
        session.receive({ntohl(sender.sin_addr.s_addr), ntohl(info->ipi_addr.s_addr),
                         ntohl(ip.ip.addr), ntohs(sender.sin_port), bytes, size_t(n)}, nowMs() - start);
    }
    std::memset(bytes, 0, size_t(n) < sizeof bytes ? size_t(n) : sizeof bytes);
    return validInfo;
}
} // namespace

uint32_t nowMs() { return uint32_t(esp_timer_get_time() / 1000); }
void pauseMs(unsigned ms) { vTaskDelay(pdMS_TO_TICKS(ms) + (pdMS_TO_TICKS(ms) == 0)); }
void stopStation() { esp_wifi_stop(); }
bool online() { return link == -1; }

bool localNetwork(LocalNet &out) {
    out = {};
    if (!online() || !ip.ip.addr) return false;
    out.self = ntohl(ip.ip.addr);
    out.mask = ntohl(ip.netmask.addr);
    out.gateway = ntohl(ip.gw.addr);
    return true;
}

bool arpResolved(uint32_t hostOrderIp) {
    if (!station || !online() || !hostOrderIp) return false;
    auto *netif = static_cast<struct netif *>(esp_netif_get_netif_impl(station));
    if (!netif) return false;
    struct Query {
        struct netif *netif;
        ip4_addr_t target;
        bool found;
    } query{netif, {htonl(hostOrderIp)}, false};
    const err_t err = tcpip_callback_wait([](void *arg) {
        auto *q = static_cast<Query *>(arg);
        eth_addr *eth = nullptr;
        const ip4_addr_t *ret = nullptr;
        q->found = etharp_find_addr(q->netif, &q->target, &eth, &ret) >= 0;
    }, &query);
    return err == ERR_OK && query.found;
}

const char *connectStation(const char *ssid, const char *password, Wifi &wifi) {
    wifi_config_t cfg{};
    if (!ssid[0]) return "SSID não configurado";
    if (std::strlen(ssid) > sizeof cfg.sta.ssid || std::strlen(password) > sizeof cfg.sta.password)
        return "Configuração Wi-Fi inválida";
    std::memcpy(cfg.sta.ssid, ssid, std::strlen(ssid));
    std::memcpy(cfg.sta.password, password, std::strlen(password));
    cfg.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_netif_init() != ESP_OK || esp_event_loop_create_default() != ESP_OK ||
        !(station = esp_netif_create_default_wifi_sta()) || esp_wifi_init(&init) != ESP_OK ||
        esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK ||
        esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, event, nullptr) != ESP_OK ||
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, event, nullptr) != ESP_OK ||
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, event, nullptr) != ESP_OK ||
        esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK ||
        esp_wifi_set_config(WIFI_IF_STA, &cfg) != ESP_OK ||
        esp_wifi_start() != ESP_OK || esp_wifi_set_ps(WIFI_PS_NONE) != ESP_OK)
        return "Falha ao iniciar Wi-Fi";

    const uint32_t start = nowMs();
    if (esp_wifi_connect() != ESP_OK) return "Falha ao iniciar Wi-Fi";
    while (link == 0 && nowMs() - start < 20000) pauseMs(50);
    switch (link.load()) {
        case -1: break;
        case 0: return "Tempo esgotado sem IPv4";
        case WIFI_REASON_NO_AP_FOUND: return "Rede não encontrada";
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT: return "Falha de autenticação";
        case WIFI_REASON_ASSOC_FAIL: return "Falha de associação";
        default: return "Conexão Wi-Fi interrompida";
    }
    if (esp_netif_get_ip_info(station, &ip) != ESP_OK || !ip.ip.addr) return "IPv4 indisponível";
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK)
        wifi = {protection(ap.authmode), ap.primary, ap.rssi};
    wifi.connectMs = nowMs() - start;
    wifi.phy = phyMode();
    return nullptr;
}

bool showStation(Panel &panel, const char *ssid, const Wifi &wifi) {
    char signal[48] = "Canal e RSSI indisponíveis";
    if (wifi.channel) std::snprintf(signal, sizeof signal, "Canal %d  %d dBm", wifi.channel, wifi.rssi);
    const bool warning = !std::strcmp(wifi.protection, "Aberta") || !std::strcmp(wifi.protection, "WEP");
    if (!panel.draw(warning ? "Atenção à proteção" : "Wi-Fi conectado", ssid, wifi.protection, signal))
        return false;
    pauseMs(4000);
    char addr[32], mask[32], gateway[32], dns[32] = "DNS indisponível";
    std::snprintf(addr, sizeof addr, "IPv4 " IPSTR, IP2STR(&ip.ip));
    std::snprintf(mask, sizeof mask, "Másc " IPSTR, IP2STR(&ip.netmask));
    std::snprintf(gateway, sizeof gateway, "GW " IPSTR, IP2STR(&ip.gw));
    esp_netif_dns_info_t server{};
    if (esp_netif_get_dns_info(station, ESP_NETIF_DNS_MAIN, &server) == ESP_OK &&
        server.ip.type == ESP_IPADDR_TYPE_V4 && server.ip.u_addr.ip4.addr)
        std::snprintf(dns, sizeof dns, "DNS " IPSTR, IP2STR(&server.ip.u_addr.ip4));
    if (!panel.draw(addr, mask, gateway, dns)) return false;
    pauseMs(5000);
    return true;
}

void observe(Observation &session, Panel &panel, bool &display) {
    const int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (!online() || !listenMulticast(fd)) {
        session.finish(online() ? End::noReceiver : End::wifiBeforeStart, 0);
    } else {
        const uint32_t start = nowMs();
        esp_ping_handle_t ping = nullptr;
        session.startGateway(startGatewayTest(ping, start));
        uint32_t next = 0;
        End reason = End::complete;
        while (nowMs() - start < windowMs) {
            if (!online()) { reason = End::wifiLost; break; }
            const uint32_t elapsed = nowMs() - start;
            if (elapsed >= next) {
                int dbm;
                if (esp_wifi_sta_get_rssi(&dbm) == ESP_OK) session.recordSignal(elapsed, dbm);
                updateGateway(session);
                display = display && progress(panel, session.report(), elapsed / 1000);
                next = (elapsed / 1000 + 1) * 1000;
            }
            if (!readPacket(fd, session, start)) { reason = End::receiverLost; break; }
        }
        if (!online()) reason = End::wifiLost;
        const uint32_t elapsed = nowMs() - start;
        if (ping) {
            esp_ping_stop(ping);
            esp_ping_delete_session(ping);
            updateGateway(session);
        }
        session.finish(reason, elapsed);
        if (reason == End::complete) display = display && progress(panel, session.report(), 60);
    }
    if (fd >= 0) close(fd);
}
} // namespace ng
