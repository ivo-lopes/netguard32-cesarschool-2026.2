#include "panel.hpp"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp32_hw_i2c.h"

namespace ng {
namespace {
// AM-032 ensaiada por USB. Compatibilidade verificada com moldura de 128 × 64.
constexpr int sda = 5, scl = 4;
constexpr uint8_t address = 0x3c;
constexpr gpio_num_t boot = GPIO_NUM_0; // nível baixo após o boot, EN é reset
u8g2_esp32_i2c_ctx_t bus{};
bool working = false;

// U8g2 não propaga erros até SendBuffer. Reter qualquer falha até o reset.
uint8_t transfer(u8x8_t *d, uint8_t msg, uint8_t arg, void *ptr) {
    working = working && u8x8_byte_esp32_hw_i2c(d, msg, arg, ptr);
    return working;
}

class Integrated final : public Panel {
    u8g2_t display_{};
    bool button_ = false;
    bool startScreen() {
        bus.cfg = {0, sda, scl, 100000, address, 100, U8G2_ESP32_PIN_UNUSED};
        if (u8g2_esp32_i2c_set_default_context(&bus) != ESP_OK) return false;
        working = true;
        u8g2_Setup_ssd1306_i2c_128x64_noname_f(
            &display_, U8G2_R0, transfer, u8x8_gpio_and_delay_esp32_i2c);
        u8g2_SetI2CAddress(&display_, address << 1);
        u8g2_InitDisplay(&display_);
        u8g2_SetPowerSave(&display_, 0);
        u8g2_SetFont(&display_, u8g2_font_5x8_tf);
        u8g2_SetFontPosTop(&display_);
        return healthy();
    }
public:
    bool begin() override {
        if (!startScreen()) return false;
        button_ = gpio_set_direction(boot, GPIO_MODE_INPUT) == ESP_OK;
        return true;
    }
    bool healthy() override {
        working = working && bus.initialized &&
            i2c_master_probe(static_cast<i2c_master_bus_handle_t>(bus.bus_handle),
                             bus.cfg.dev_addr_7bit, 30) == ESP_OK;
        return working;
    }
    bool draw(const char *a, const char *b, const char *c, const char *d) override {
        if (!healthy()) return false;
        const unsigned width = u8g2_GetDisplayWidth(&display_);
        const unsigned height = u8g2_GetDisplayHeight(&display_);
        u8g2_ClearBuffer(&display_);
        unsigned y = 0;
        const char *lines[] = {a, b, c, d};
        for (auto line : lines) {
            // Nunca cortar o endereço na confirmação. Quebra entre caracteres UTF-8.
            do {
                char row[104]{};
                size_t n = 0;
                while (line[n]) {
                    size_t end = n + 1;
                    while ((line[end] & 0xc0) == 0x80) ++end;
                    if (end >= sizeof row) return false;
                    for (size_t j = n; j < end; ++j) row[j] = line[j];
                    if (u8g2_GetUTF8Width(&display_, row) > width) {
                        row[n] = 0;
                        break;
                    }
                    n = end;
                }
                if ((!n && *line) || y + 8 > height) return false;
                u8g2_DrawUTF8(&display_, 0, y, row);
                line += n;
                y += height >= 48 ? 10 : 8;
            } while (*line);
        }
        u8g2_SendBuffer(&display_);
        return working;
    }
    const char *cancelHint() override { return button_ ? "Toque para cancelar" : nullptr; }
    Key key() override {
        if (!button_) return Key::fault;
        return gpio_get_level(boot) == 0 ? Key::confirm : Key::released;
    }
};
} // namespace

Panel &board() {
    static Integrated panel;
    return panel;
}
} // namespace ng
