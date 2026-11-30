#include "oled.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"

static const char *TAG = "oled_ssd1306";

/* SSD1306 page buffer: 128 columns x 8 pages = 1024 bytes. */
static uint8_t s_framebuffer[OLED_FRAMEBUFFER_SIZE];
static i2c_master_bus_handle_t s_bus_handle = NULL;
static i2c_master_dev_handle_t s_oled_handle = NULL;
static SemaphoreHandle_t s_mutex = NULL;
static bool s_initialized = false;
static bool s_owns_bus = false;

/* Each row is a 5-bit pattern, bit 4 is the leftmost pixel. ASCII 0x20..0x7E. */
static const uint8_t s_font5x7[95][7] = {
    /* ' ' */ {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    /* '!' */ {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04},
    /* '"' */ {0x0A, 0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00},
    /* '#' */ {0x0A, 0x1F, 0x0A, 0x0A, 0x1F, 0x0A, 0x00},
    /* '$' */ {0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04},
    /* '%' */ {0x19, 0x1A, 0x04, 0x08, 0x16, 0x06, 0x00},
    /* '&' */ {0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D},
    /* "'" */ {0x04, 0x04, 0x02, 0x00, 0x00, 0x00, 0x00},
    /* '(' */ {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02},
    /* ')' */ {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08},
    /* '*' */ {0x00, 0x15, 0x0E, 0x1F, 0x0E, 0x15, 0x00},
    /* '+' */ {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00},
    /* ',' */ {0x00, 0x00, 0x00, 0x00, 0x06, 0x04, 0x08},
    /* '-' */ {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00},
    /* '.' */ {0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x06},
    /* '/' */ {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10},
    /* '0' */ {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E},
    /* '1' */ {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    /* '2' */ {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F},
    /* '3' */ {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E},
    /* '4' */ {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02},
    /* '5' */ {0x1F, 0x10, 0x10, 0x1E, 0x01, 0x01, 0x1E},
    /* '6' */ {0x0E, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x0E},
    /* '7' */ {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    /* '8' */ {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},
    /* '9' */ {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E},
    /* ':' */ {0x00, 0x06, 0x06, 0x00, 0x06, 0x06, 0x00},
    /* ';' */ {0x00, 0x06, 0x06, 0x00, 0x06, 0x04, 0x08},
    /* '<' */ {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02},
    /* '=' */ {0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00, 0x00},
    /* '>' */ {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08},
    /* '?' */ {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04},
    /* '@' */ {0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E},
    /* 'A' */ {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},
    /* 'B' */ {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E},
    /* 'C' */ {0x0F, 0x10, 0x10, 0x10, 0x10, 0x10, 0x0F},
    /* 'D' */ {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E},
    /* 'E' */ {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F},
    /* 'F' */ {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10},
    /* 'G' */ {0x0F, 0x10, 0x10, 0x17, 0x11, 0x11, 0x0F},
    /* 'H' */ {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},
    /* 'I' */ {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E},
    /* 'J' */ {0x01, 0x01, 0x01, 0x01, 0x11, 0x11, 0x0E},
    /* 'K' */ {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11},
    /* 'L' */ {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F},
    /* 'M' */ {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11},
    /* 'N' */ {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11},
    /* 'O' */ {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},
    /* 'P' */ {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10},
    /* 'Q' */ {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D},
    /* 'R' */ {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11},
    /* 'S' */ {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E},
    /* 'T' */ {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},
    /* 'U' */ {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},
    /* 'V' */ {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04},
    /* 'W' */ {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A},
    /* 'X' */ {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11},
    /* 'Y' */ {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04},
    /* 'Z' */ {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F},
    /* '[' */ {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E},
    /* '\' */ {0x10, 0x08, 0x08, 0x04, 0x02, 0x02, 0x01},
    /* ']' */ {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E},
    /* '^' */ {0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00},
    /* '_' */ {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F},
    /* '`' */ {0x08, 0x04, 0x02, 0x00, 0x00, 0x00, 0x00},
    /* 'a' */ {0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F},
    /* 'b' */ {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x1E},
    /* 'c' */ {0x00, 0x00, 0x0E, 0x11, 0x10, 0x11, 0x0E},
    /* 'd' */ {0x01, 0x01, 0x0D, 0x13, 0x11, 0x11, 0x0F},
    /* 'e' */ {0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E},
    /* 'f' */ {0x06, 0x09, 0x08, 0x1C, 0x08, 0x08, 0x08},
    /* 'g' */ {0x00, 0x0F, 0x11, 0x11, 0x0F, 0x01, 0x0E},
    /* 'h' */ {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x11},
    /* 'i' */ {0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E},
    /* 'j' */ {0x02, 0x00, 0x06, 0x02, 0x02, 0x12, 0x0C},
    /* 'k' */ {0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12},
    /* 'l' */ {0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E},
    /* 'm' */ {0x00, 0x00, 0x1A, 0x15, 0x15, 0x15, 0x15},
    /* 'n' */ {0x00, 0x00, 0x16, 0x19, 0x11, 0x11, 0x11},
    /* 'o' */ {0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E},
    /* 'p' */ {0x00, 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10},
    /* 'q' */ {0x00, 0x0F, 0x11, 0x11, 0x0F, 0x01, 0x01},
    /* 'r' */ {0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10},
    /* 's' */ {0x00, 0x00, 0x0F, 0x10, 0x0E, 0x01, 0x1E},
    /* 't' */ {0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06},
    /* 'u' */ {0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D},
    /* 'v' */ {0x00, 0x00, 0x11, 0x11, 0x11, 0x0A, 0x04},
    /* 'w' */ {0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0A},
    /* 'x' */ {0x00, 0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11},
    /* 'y' */ {0x00, 0x11, 0x11, 0x11, 0x0F, 0x01, 0x0E},
    /* 'z' */ {0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F},
    /* '{' */ {0x02, 0x04, 0x04, 0x08, 0x04, 0x04, 0x02},
    /* '|' */ {0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},
    /* '}' */ {0x08, 0x04, 0x04, 0x02, 0x04, 0x04, 0x08},
    /* '~' */ {0x00, 0x00, 0x09, 0x16, 0x00, 0x00, 0x00},
};

static esp_err_t oled_send_commands(const uint8_t *commands, size_t count)
{
    if (s_oled_handle == NULL || commands == NULL || count == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    /* SSD1306 control byte 0x00 means following bytes are commands. */
    uint8_t packet[1 + 16];
    if (count > 16) {
        return ESP_ERR_INVALID_SIZE;
    }
    packet[0] = 0x00;
    memcpy(&packet[1], commands, count);
    return i2c_master_transmit(s_oled_handle, packet, count + 1, -1);
}

static esp_err_t oled_flush_framebuffer(void)
{
    if (s_oled_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Page addressing mode: transfer one 8-pixel-high page per transaction. */
    uint8_t command_packet[4];
    uint8_t data_packet[1 + OLED_WIDTH];
    data_packet[0] = 0x40; /* SSD1306 control byte: following bytes are display data. */

    for (uint8_t page = 0; page < (OLED_HEIGHT / 8); ++page) {
        command_packet[0] = 0x00;
        command_packet[1] = (uint8_t)(0xB0U | page); /* Set page address. */
        command_packet[2] = 0x00;                   /* Column low nibble = 0. */
        command_packet[3] = 0x10;                   /* Column high nibble = 0. */

        esp_err_t err = i2c_master_transmit(
            s_oled_handle, command_packet, sizeof(command_packet), -1);
        if (err != ESP_OK) {
            return err;
        }

        memcpy(&data_packet[1], &s_framebuffer[page * OLED_WIDTH], OLED_WIDTH);
        err = i2c_master_transmit(
            s_oled_handle, data_packet, sizeof(data_packet), -1);
        if (err != ESP_OK) {
            return err;
        }
    }

    return ESP_OK;
}

static void oled_draw_pixel(int x, int y, bool on)
{
    if (x < 0 || x >= OLED_WIDTH || y < 0 || y >= OLED_HEIGHT) {
        return;
    }

    const size_t index = (size_t)x + ((size_t)y / 8U) * OLED_WIDTH;
    const uint8_t mask = (uint8_t)(1U << (y & 0x07));

    if (on) {
        s_framebuffer[index] |= mask;
    } else {
        s_framebuffer[index] &= (uint8_t)~mask;
    }
}

static void oled_draw_char(int x, int y, unsigned char c)
{
    if (c < 0x20 || c > 0x7E) {
        c = '?';
    }

    const uint8_t *glyph = s_font5x7[c - 0x20];

    /* 6x8 cell: 5x7 glyph plus one-pixel spacing right and bottom. */
    for (int row = 0; row < 8; ++row) {
        const uint8_t bits = (row < 7) ? glyph[row] : 0;
        for (int col = 0; col < 6; ++col) {
            const bool pixel_on = (row < 7 && col < 5)
                ? ((bits & (uint8_t)(1U << (4 - col))) != 0)
                : false;
            oled_draw_pixel(x + col, y + row, pixel_on);
        }
    }
}

static esp_err_t oled_attach_and_initialize(i2c_master_bus_handle_t bus_handle)
{
    if (bus_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    const i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OLED_I2C_ADDRESS,
        .scl_speed_hz = OLED_I2C_SPEED_HZ,
    };

    esp_err_t err = i2c_master_bus_add_device(
        bus_handle, &device_config, &s_oled_handle);
    if (err != ESP_OK) {
        s_oled_handle = NULL;
        return err;
    }

    /* SSD1306 init sequence for 128x64, internal charge pump, page addressing. */
    static const uint8_t init_commands[] = {
        0xAE,             /* Display OFF */
        0xD5, 0x80,       /* Display clock divide */
        0xA8, 0x3F,       /* Multiplex ratio: 1/64 */
        0xD3, 0x00,       /* Display offset */
        0x40,             /* Start line = 0 */
        0x8D, 0x14,       /* Enable charge pump */
        0x20, 0x02,       /* Page addressing mode */
        0xA1,             /* Segment remap */
        0xC8,             /* COM scan direction remap */
        0xDA, 0x12,       /* COM pin configuration for 128x64 */
        0x81, 0x7F,       /* Contrast */
        0xD9, 0xF1,       /* Pre-charge period */
        0xDB, 0x40,       /* VCOMH deselect level */
        0xA4,             /* Display follows RAM */
        0xA6,             /* Normal (not inverse) display */
        0xAF              /* Display ON */
    };

    /* Commands are sent in chunks because the helper uses a small stack packet. */
    for (size_t offset = 0; offset < sizeof(init_commands);) {
        size_t chunk = sizeof(init_commands) - offset;
        if (chunk > 16) {
            chunk = 16;
        }
        err = oled_send_commands(&init_commands[offset], chunk);
        if (err != ESP_OK) {
            (void)i2c_master_bus_rm_device(s_oled_handle);
            s_oled_handle = NULL;
            return err;
        }
        offset += chunk;
    }

    memset(s_framebuffer, 0, sizeof(s_framebuffer));
    err = oled_flush_framebuffer();
    if (err != ESP_OK) {
        (void)i2c_master_bus_rm_device(s_oled_handle);
        s_oled_handle = NULL;
        return err;
    }

    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        (void)i2c_master_bus_rm_device(s_oled_handle);
        s_oled_handle = NULL;
        return ESP_ERR_NO_MEM;
    }

    s_bus_handle = bus_handle;
    s_initialized = true;
    ESP_LOGI(TAG, "SSD1306 initialized at I2C address 0x%02X", OLED_I2C_ADDRESS);
    return ESP_OK;
}

esp_err_t oled_init(i2c_port_num_t port, int sda, int scl)
{
    if (s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (sda < 0 || scl < 0 || sda == scl) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Standalone mode: this library creates and owns the I2C bus. */
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = port,
        .sda_io_num = sda,
        .scl_io_num = scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    i2c_master_bus_handle_t bus_handle = NULL;
    esp_err_t err = i2c_new_master_bus(&bus_config, &bus_handle);
    if (err != ESP_OK) {
        return err;
    }

    err = oled_attach_and_initialize(bus_handle);
    if (err != ESP_OK) {
        (void)i2c_del_master_bus(bus_handle);
        return err;
    }

    s_owns_bus = true;
    return ESP_OK;
}

esp_err_t oled_init_with_bus(i2c_master_bus_handle_t bus_handle)
{
    /* Shared-bus mode: the application creates/owns the bus. */
    esp_err_t err = oled_attach_and_initialize(bus_handle);
    if (err == ESP_OK) {
        s_owns_bus = false;
    }
    return err;
}

esp_err_t oled_clear(void)
{
    if (!s_initialized || s_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }
    memset(s_framebuffer, 0, sizeof(s_framebuffer));
    xSemaphoreGive(s_mutex);
    return ESP_OK;
}

esp_err_t oled_print_string(int x, int y, const char *text)
{
    if (!s_initialized || s_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (text == NULL || x < 0 || y < 0 || x >= OLED_WIDTH || y >= OLED_HEIGHT) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(s_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }

    const int start_x = x;
    while (*text != '\0') {
        if (*text == '\n') {
            x = start_x;
            y += 8;
            ++text;
            if (y >= OLED_HEIGHT) {
                break;
            }
            continue;
        }

        if (x + 6 > OLED_WIDTH) {
            break; /* No automatic wrapping; stop at the right edge. */
        }
        oled_draw_char(x, y, (unsigned char)*text);
        x += 6;
        ++text;
    }

    xSemaphoreGive(s_mutex);
    return ESP_OK;
}

esp_err_t oled_update(void)
{
    if (!s_initialized || s_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }
    esp_err_t err = oled_flush_framebuffer();
    xSemaphoreGive(s_mutex);
    return err;
}

esp_err_t oled_deinit(void)
{
    if (!s_initialized || s_oled_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Stop calling the OLED API from all tasks before deinitializing. */
    if (s_mutex != NULL) {
        vSemaphoreDelete(s_mutex);
        s_mutex = NULL;
    }

    esp_err_t err = i2c_master_bus_rm_device(s_oled_handle);
    s_oled_handle = NULL;

    if (s_owns_bus && s_bus_handle != NULL) {
        esp_err_t bus_err = i2c_del_master_bus(s_bus_handle);
        if (err == ESP_OK) {
            err = bus_err;
        }
    }

    s_bus_handle = NULL;
    s_initialized = false;
    s_owns_bus = false;
    memset(s_framebuffer, 0, sizeof(s_framebuffer));
    return err;
}
