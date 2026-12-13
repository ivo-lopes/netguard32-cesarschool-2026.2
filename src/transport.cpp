#include "platform.hpp"
#include "esp_netif_sntp.h"
#include "esp_tls.h"
#include <cstring>
#include <ctime>

namespace ng {
namespace {
bool synchronize(const char *server) {
    esp_sntp_config_t settings = ESP_NETIF_SNTP_DEFAULT_CONFIG(server);
    if (esp_netif_sntp_init(&settings) != ESP_OK) return false;
    const auto result = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(12000));
    esp_netif_sntp_deinit();
    return result == ESP_OK && std::time(nullptr) >= 1704067200; // 2024-01-01 UTC
}

class Tls final : public Channel {
    esp_tls_t *socket_ = esp_tls_init();
    Panel &panel_;
    uint32_t start_ = nowMs();
public:
    explicit Tls(Panel &panel) : panel_(panel) {}
    ~Tls() { if (socket_) esp_tls_conn_destroy(socket_); }
    bool connect(const Mail &mail) {
        esp_tls_cfg_t cfg{};
        cfg.cacert_buf = reinterpret_cast<const unsigned char *>(mail.ca);
        cfg.cacert_bytes = std::strlen(mail.ca) + 1;
        cfg.common_name = mail.host;
        cfg.skip_common_name = false;
        cfg.timeout_ms = 10000;
        return socket_ && healthy() &&
               esp_tls_conn_new_sync(mail.host, std::strlen(mail.host), mail.port, &cfg, socket_) == 1;
    }
    bool healthy() override { return online() && panel_.healthy() && nowMs() - start_ < 60000; }
    bool write(const char *data, size_t n) override {
        while (n) {
            if (!healthy()) return false;
            const int sent = esp_tls_conn_write(socket_, data, n);
            if (sent <= 0) return false;
            n -= sent;
            data += sent;
        }
        return true;
    }
    int readByte() override {
        uint8_t c;
        if (nowMs() - start_ >= 60000 || esp_tls_conn_read(socket_, &c, 1) != 1) return -1;
        return c;
    }
};
} // namespace

const char *submit(const Mail &mail, const Report &report, Panel &panel) {
    if (!panel.healthy() || !online() || !mail.ready()) return "Envio bloqueado";
    if (!synchronize(mail.timeServer)) return "Relógio sem sincronização";
    Tls tls(panel);
    if (!tls.connect(mail)) return "Falha na conexão TLS";
    switch (smtp(tls, mail, report)) {
        case Delivery::accepted: return "Aceito pelo SMTP";
        case Delivery::authRejected: return "Autenticação SMTP recusada";
        case Delivery::recipientRejected: return "Destinatário recusado";
        case Delivery::uncertain: return "Aceite desconhecido";
        default: return "Falha no envio SMTP";
    }
}
} // namespace ng
