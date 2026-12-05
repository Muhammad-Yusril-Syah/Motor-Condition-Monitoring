#include "nn2_config.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "nvs_flash.h"

#define NVS_NAMESPACE "coldcfg"

#define KEY_PROFILE "profile"
#define KEY_TMIN    "tmin"
#define KEY_TMAX    "tmax"
#define KEY_IMPACT  "impact"
#define KEY_DEVID   "devid"
#define KEY_CAL_X   "aox"
#define KEY_CAL_Y   "aoy"
#define KEY_CAL_Z   "aoz"

#define CAL_OFFSET_LIMIT_G 4.0f
#define DEFAULT_IMPACT_G   3.0f
#define DEFAULT_DEVICE_ID  "COLD-01"

static const char *TAG = "nn2_config";

static SemaphoreHandle_t s_mutex;
static cold_cfg_t s_cfg;
static float s_cal_x;
static float s_cal_y;
static float s_cal_z;
static bool s_initialized;

static cold_cfg_t default_config(void)
{
    cold_cfg_t cfg = {0};
    cfg.profile = PROFILE_CHILLED;
    cfg.temp_min_c = 2.0f;
    cfg.temp_max_c = 8.0f;
    cfg.impact_g = DEFAULT_IMPACT_G;
    (void)snprintf(cfg.device_id, sizeof(cfg.device_id), "%s", DEFAULT_DEVICE_ID);
    return cfg;
}

static bool device_id_valid(const char *id)
{
    if (id == NULL || id[0] == '\0') {
        return false;
    }

    size_t len = 0;
    while (len < COLD_DEVICE_ID_LEN && id[len] != '\0') {
        ++len;
    }
    if (len == 0 || len >= COLD_DEVICE_ID_LEN) {
        return false;
    }

    for (size_t i = 0; i < len; ++i) {
        const unsigned char ch = (unsigned char)id[i];
        if (!(isalnum(ch) || ch == '.' || ch == '_' || ch == '-')) {
            return false;
        }
    }
    return true;
}

static bool cfg_valid(const cold_cfg_t *cfg)
{
    if (cfg == NULL) {
        return false;
    }

    if ((int)cfg->profile < (int)PROFILE_CHILLED ||
        (int)cfg->profile > (int)PROFILE_CUSTOM) {
        return false;
    }

    if (!isfinite(cfg->temp_min_c) || !isfinite(cfg->temp_max_c) ||
        !isfinite(cfg->impact_g)) {
        return false;
    }

    if (cfg->temp_min_c < -40.0f || cfg->temp_min_c > 60.0f ||
        cfg->temp_max_c < -40.0f || cfg->temp_max_c > 60.0f ||
        cfg->temp_max_c <= cfg->temp_min_c) {
        return false;
    }

    if (cfg->impact_g < 0.5f || cfg->impact_g > COLD_ACCEL_RANGE_G) {
        return false;
    }

    return device_id_valid(cfg->device_id);
}

void nn2_config_apply_preset(cold_cfg_t *cfg, cold_profile_t profile)
{
    if (cfg == NULL) {
        return;
    }

    cfg->profile = profile;

    switch (profile) {
    case PROFILE_CHILLED:
        cfg->temp_min_c = 2.0f;
        cfg->temp_max_c = 8.0f;
        break;

    case PROFILE_FROZEN:
        cfg->temp_min_c = -18.0f;
        cfg->temp_max_c = -15.0f;
        break;

    case PROFILE_CUSTOM:
    default:
        /* Keep caller-supplied limits for a custom profile. */
        break;
    }
}

static esp_err_t get_float_blob(nvs_handle_t nvs, const char *key, float *value)
{
    size_t size = sizeof(*value);
    esp_err_t err = nvs_get_blob(nvs, key, value, &size);
    if (err == ESP_OK && size != sizeof(*value)) {
        return ESP_ERR_INVALID_SIZE;
    }
    return err;
}

static esp_err_t set_float_blob(nvs_handle_t nvs, const char *key, float value)
{
    return nvs_set_blob(nvs, key, &value, sizeof(value));
}

static esp_err_t store_config(nvs_handle_t nvs, const cold_cfg_t *cfg)
{
    esp_err_t err;
    err = nvs_set_u8(nvs, KEY_PROFILE, (uint8_t)cfg->profile);
    if (err != ESP_OK) return err;

    err = set_float_blob(nvs, KEY_TMIN, cfg->temp_min_c);
    if (err != ESP_OK) return err;

    err = set_float_blob(nvs, KEY_TMAX, cfg->temp_max_c);
    if (err != ESP_OK) return err;

    err = set_float_blob(nvs, KEY_IMPACT, cfg->impact_g);
    if (err != ESP_OK) return err;

    err = nvs_set_str(nvs, KEY_DEVID, cfg->device_id);
    if (err != ESP_OK) return err;

    return ESP_OK;
}

esp_err_t nn2_config_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }

    if (s_mutex == NULL) {
        s_mutex = xSemaphoreCreateMutex();
        if (s_mutex == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open(%s) failed: %s", NVS_NAMESPACE, esp_err_to_name(err));
        return err;
    }

    cold_cfg_t cfg = default_config();
    uint8_t profile = (uint8_t)cfg.profile;
    size_t id_size = sizeof(cfg.device_id);
    bool changed = false;

    esp_err_t read_err = nvs_get_u8(nvs, KEY_PROFILE, &profile);
    if (read_err == ESP_OK) {
        cfg.profile = (cold_profile_t)profile;
    } else if (read_err == ESP_ERR_NVS_NOT_FOUND) {
        changed = true;
    } else {
        err = read_err;
        goto done;
    }

    read_err = get_float_blob(nvs, KEY_TMIN, &cfg.temp_min_c);
    if (read_err == ESP_ERR_NVS_NOT_FOUND) changed = true;
    else if (read_err != ESP_OK) { err = read_err; goto done; }

    read_err = get_float_blob(nvs, KEY_TMAX, &cfg.temp_max_c);
    if (read_err == ESP_ERR_NVS_NOT_FOUND) changed = true;
    else if (read_err != ESP_OK) { err = read_err; goto done; }

    read_err = get_float_blob(nvs, KEY_IMPACT, &cfg.impact_g);
    if (read_err == ESP_ERR_NVS_NOT_FOUND) changed = true;
    else if (read_err != ESP_OK) { err = read_err; goto done; }

    read_err = nvs_get_str(nvs, KEY_DEVID, cfg.device_id, &id_size);
    if (read_err == ESP_ERR_NVS_NOT_FOUND) changed = true;
    else if (read_err != ESP_OK) { err = read_err; goto done; }

    /* Preset profiles own their temperature limits. This also repairs a partial
     * NVS record where a profile exists but one of its limit keys does not. */
    if (cfg.profile != PROFILE_CUSTOM) {
        nn2_config_apply_preset(&cfg, cfg.profile);
    }

    if (!cfg_valid(&cfg)) {
        ESP_LOGW(TAG, "stored config invalid; restoring defaults");
        cfg = default_config();
        changed = true;
    }

    /* Initialize missing calibration keys to zero without overwriting stored values. */
    s_cal_x = 0.0f;
    s_cal_y = 0.0f;
    s_cal_z = 0.0f;

    read_err = get_float_blob(nvs, KEY_CAL_X, &s_cal_x);
    if (read_err == ESP_ERR_NVS_NOT_FOUND) {
        s_cal_x = 0.0f;
        err = set_float_blob(nvs, KEY_CAL_X, s_cal_x);
        if (err != ESP_OK) goto done;
    } else if (read_err != ESP_OK) { err = read_err; goto done; }

    read_err = get_float_blob(nvs, KEY_CAL_Y, &s_cal_y);
    if (read_err == ESP_ERR_NVS_NOT_FOUND) {
        s_cal_y = 0.0f;
        err = set_float_blob(nvs, KEY_CAL_Y, s_cal_y);
        if (err != ESP_OK) goto done;
    } else if (read_err != ESP_OK) { err = read_err; goto done; }

    read_err = get_float_blob(nvs, KEY_CAL_Z, &s_cal_z);
    if (read_err == ESP_ERR_NVS_NOT_FOUND) {
        s_cal_z = 0.0f;
        err = set_float_blob(nvs, KEY_CAL_Z, s_cal_z);
        if (err != ESP_OK) goto done;
    } else if (read_err != ESP_OK) { err = read_err; goto done; }

    if (!isfinite(s_cal_x) || !isfinite(s_cal_y) || !isfinite(s_cal_z) ||
        fabsf(s_cal_x) > CAL_OFFSET_LIMIT_G ||
        fabsf(s_cal_y) > CAL_OFFSET_LIMIT_G ||
        fabsf(s_cal_z) > CAL_OFFSET_LIMIT_G) {
        ESP_LOGW(TAG, "stored accelerometer offsets invalid; restoring zero offsets");
        s_cal_x = 0.0f;
        s_cal_y = 0.0f;
        s_cal_z = 0.0f;
        err = set_float_blob(nvs, KEY_CAL_X, s_cal_x);
        if (err != ESP_OK) goto done;
        err = set_float_blob(nvs, KEY_CAL_Y, s_cal_y);
        if (err != ESP_OK) goto done;
        err = set_float_blob(nvs, KEY_CAL_Z, s_cal_z);
        if (err != ESP_OK) goto done;
    }

    if (changed) {
        err = store_config(nvs, &cfg);
        if (err != ESP_OK) goto done;
    }

    err = nvs_commit(nvs);
    if (err != ESP_OK) goto done;

    if (xSemaphoreTake(s_mutex, portMAX_DELAY) != pdTRUE) {
        err = ESP_FAIL;
        goto done;
    }
    s_cfg = cfg;
    xSemaphoreGive(s_mutex);

    s_initialized = true;
    ESP_LOGI(TAG, "config loaded: profile=%s temp=%.1f..%.1f C impact=%.1f g id=%s",
             cold_profile_name(cfg.profile), cfg.temp_min_c, cfg.temp_max_c,
             cfg.impact_g, cfg.device_id);
    err = ESP_OK;

done:
    nvs_close(nvs);
    return err;
}

esp_err_t nn2_config_get(cold_cfg_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_initialized || s_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }
    *out = s_cfg;
    xSemaphoreGive(s_mutex);
    return ESP_OK;
}

esp_err_t nn2_config_set(const cold_cfg_t *cfg)
{
    if (!s_initialized || cfg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if ((int)cfg->profile < (int)PROFILE_CHILLED ||
        (int)cfg->profile > (int)PROFILE_CUSTOM) {
        return ESP_ERR_INVALID_ARG;
    }

    cold_cfg_t copy = *cfg;

    /* Presets override stale limits supplied by the client. */
    if (copy.profile != PROFILE_CUSTOM) {
        char id[COLD_DEVICE_ID_LEN];
        memcpy(id, copy.device_id, sizeof(id));
        nn2_config_apply_preset(&copy, copy.profile);
        memcpy(copy.device_id, id, sizeof(copy.device_id));
    }

    if (!cfg_valid(&copy)) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) return err;

    err = store_config(nvs, &copy);
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    if (err != ESP_OK) return err;

    if (xSemaphoreTake(s_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }
    s_cfg = copy;
    xSemaphoreGive(s_mutex);

    ESP_LOGI(TAG, "config saved: profile=%s temp=%.1f..%.1f C impact=%.1f g id=%s",
             cold_profile_name(copy.profile), copy.temp_min_c, copy.temp_max_c,
             copy.impact_g, copy.device_id);
    return ESP_OK;
}

esp_err_t nn2_config_get_cal(float *ox, float *oy, float *oz)
{
    if (ox == NULL || oy == NULL || oz == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_initialized || s_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }
    *ox = s_cal_x;
    *oy = s_cal_y;
    *oz = s_cal_z;
    xSemaphoreGive(s_mutex);
    return ESP_OK;
}

esp_err_t nn2_config_set_cal(float ox, float oy, float oz)
{
    if (!s_initialized || s_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!isfinite(ox) || !isfinite(oy) || !isfinite(oz) ||
        fabsf(ox) > CAL_OFFSET_LIMIT_G ||
        fabsf(oy) > CAL_OFFSET_LIMIT_G ||
        fabsf(oz) > CAL_OFFSET_LIMIT_G) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) return err;

    err = set_float_blob(nvs, KEY_CAL_X, ox);
    if (err == ESP_OK) err = set_float_blob(nvs, KEY_CAL_Y, oy);
    if (err == ESP_OK) err = set_float_blob(nvs, KEY_CAL_Z, oz);
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    if (err != ESP_OK) return err;

    if (xSemaphoreTake(s_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }
    s_cal_x = ox;
    s_cal_y = oy;
    s_cal_z = oz;
    xSemaphoreGive(s_mutex);

    ESP_LOGI(TAG, "accelerometer offsets saved: %.3f/%.3f/%.3f g", ox, oy, oz);
    return ESP_OK;
}
