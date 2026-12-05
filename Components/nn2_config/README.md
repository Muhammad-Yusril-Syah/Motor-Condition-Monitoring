# nn2_config component

ESP-IDF NVS-backed Cold Chain runtime configuration.

## Files

- `include/nn2_config.h`
- `nn2_config.c`
- `CMakeLists.txt`

## NVS namespace and keys

Namespace: `coldcfg`

- `profile` — profile enum (`u8`)
- `tmin`, `tmax`, `impact` — `float` blobs
- `devid` — NVS string
- `aox`, `aoy`, `aoz` — calibration offset `float` blobs

## Initial defaults

When NVS keys are absent, the component initializes:

- Profile: Chilled
- Temperature limits: 2.0 to 8.0 °C
- Impact threshold: 3.0 g
- Device ID: `COLD-01`
- Accelerometer offsets: 0.0 g on all axes

The impact default follows the 3.0 g value shown in the supplied project documentation's OLED example. Confirm the group's intended commissioning threshold before using the device operationally.

## Required shared type

`nn2_types.h` must define `COLD_DEVICE_ID_LEN` and `COLD_ACCEL_RANGE_G` (16.0f), along with the types/enums used by `cold_cfg_t`.

## Install

Copy this folder to `components/nn2_config/` and add `nn2_config` to the `REQUIRES` list of any component that includes `nn2_config.h`, notably `nn2_app` and later `nn2_wifi`.

Call `nvs_flash_init()` (including the ESP-IDF-recommended erase-and-retry handling for `ESP_ERR_NVS_NO_FREE_PAGES` or `ESP_ERR_NVS_NEW_VERSION_FOUND`) before `nn2_config_init()`.
