#include "settings.h"
#include <esp_log.h>
#include <nvs_flash.h>

namespace tab5::settings {

namespace {
constexpr char _tag[] = "settings";
}

bool init()
{
    const auto error = nvs_flash_init();
    if (error != ESP_OK) {
        ESP_LOGE(_tag, "NVS unavailable: %s", esp_err_to_name(error));
        return false;
    }
    return true;
}

std::optional<uint8_t> read(const char* key, uint8_t minimum)
{
    nvs_handle_t handle;
    uint8_t value = 0;
    auto error    = nvs_open(_tag, NVS_READONLY, &handle);
    if (error == ESP_OK) {
        error = nvs_get_u8(handle, key, &value);
        nvs_close(handle);
    }
    if (error == ESP_OK) {
        if (value >= minimum && value <= 100 && value % 20 == 0) return value;
        ESP_LOGW(_tag, "Invalid %s level: %u", key, value);
    } else if (error != ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGW(_tag, "Reading %s failed: %s", key, esp_err_to_name(error));
    }
    return std::nullopt;
}

void write(const char* key, uint8_t value)
{
    nvs_handle_t handle;
    auto error = nvs_open(_tag, NVS_READWRITE, &handle);
    if (error == ESP_OK) {
        error = nvs_set_u8(handle, key, value);
        if (error == ESP_OK) error = nvs_commit(handle);
        nvs_close(handle);
    }
    if (error != ESP_OK) ESP_LOGW(_tag, "Saving %s failed: %s", key, esp_err_to_name(error));
}

}  // namespace tab5::settings
