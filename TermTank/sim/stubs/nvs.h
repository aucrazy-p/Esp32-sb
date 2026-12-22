#pragma once

#include <cstddef>
#include <cstdint>

#include "esp_err.h"

using nvs_handle_t = uint32_t;
enum nvs_open_mode_t { NVS_READONLY, NVS_READWRITE };
enum nvs_type_t { NVS_TYPE_BLOB };

inline constexpr esp_err_t ESP_ERR_NVS_NOT_FOUND = 0x1102;
inline constexpr esp_err_t ESP_ERR_NVS_TYPE_MISMATCH = 0x1103;
inline constexpr esp_err_t ESP_ERR_NVS_INVALID_HANDLE = 0x1107;
inline constexpr esp_err_t ESP_ERR_NVS_INVALID_LENGTH = 0x110c;
inline constexpr esp_err_t ESP_ERR_NVS_INVALID_STATE = 0x110b;

void sim_nvs_configure(const char* root);
bool sim_nvs_use_board(const char* board);

esp_err_t nvs_open(const char* name, nvs_open_mode_t mode, nvs_handle_t* handle);
void nvs_close(nvs_handle_t handle);
esp_err_t nvs_get_blob(nvs_handle_t handle, const char* key, void* output, size_t* size);
esp_err_t nvs_find_key(nvs_handle_t handle, const char* key, nvs_type_t* type);
esp_err_t nvs_set_blob(nvs_handle_t handle, const char* key, const void* data, size_t size);
esp_err_t nvs_erase_key(nvs_handle_t handle, const char* key);
esp_err_t nvs_commit(nvs_handle_t handle);
