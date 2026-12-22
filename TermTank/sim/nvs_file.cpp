#include "nvs.h"

#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "nvs_flash.h"

namespace {

namespace fs = std::filesystem;

struct PendingWrite {
    std::string key;
    std::optional<std::vector<char>> blob;
};

struct Handle {
    fs::path directory;
    std::optional<PendingWrite> pending;
};

fs::path root_directory;
fs::path board_directory;
std::vector<std::optional<Handle>> handles;

Handle* find_handle(nvs_handle_t id)
{
    return id > 0 && id <= handles.size() && handles[id - 1] ? &*handles[id - 1] : nullptr;
}

esp_err_t write_blob(const fs::path& path, const std::vector<char>& blob)
{
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    if (error) {
        return ESP_FAIL;
    }

    auto temp = path;
    temp += "." + std::to_string(std::random_device{}()) + ".new";
    std::ofstream output(temp, std::ios::binary | std::ios::trunc);
    output.write(blob.data(), static_cast<std::streamsize>(blob.size()));
    output.close();
    if (output) {
        fs::rename(temp, path, error);
        if (!error) {
            return ESP_OK;
        }
    }
    fs::remove(temp, error);
    return ESP_FAIL;
}

}

void sim_nvs_configure(const char* root)
{
    root_directory = fs::path{reinterpret_cast<const char8_t*>(root)};
}

bool sim_nvs_use_board(const char* board)
{
    handles.clear();
    board_directory = root_directory.empty() ? fs::path{} : root_directory / board;
    return !board_directory.empty();
}

esp_err_t nvs_flash_init()
{
    return ESP_OK;
}

esp_err_t nvs_open(const char* name, nvs_open_mode_t, nvs_handle_t* id)
{
    Handle handle{board_directory.empty() ? fs::path{} : board_directory / name, std::nullopt};
    for (size_t slot = 0; slot < handles.size(); ++slot) {
        if (!handles[slot]) {
            handles[slot] = std::move(handle);
            *id = static_cast<nvs_handle_t>(slot + 1);
            return ESP_OK;
        }
    }
    handles.emplace_back(std::move(handle));
    *id = static_cast<nvs_handle_t>(handles.size());
    return ESP_OK;
}

void nvs_close(nvs_handle_t id)
{
    if (find_handle(id)) {
        handles[id - 1].reset();
    }
}

esp_err_t nvs_get_blob(nvs_handle_t id, const char* key, void* output, size_t* size)
{
    const auto* handle = find_handle(id);
    if (!handle) {
        return ESP_ERR_NVS_INVALID_HANDLE;
    }
    if (handle->directory.empty()) {
        return ESP_ERR_NVS_NOT_FOUND;
    }

    const auto path = handle->directory / key;
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) {
        std::error_code error;
        return fs::exists(path, error) || error ? ESP_FAIL : ESP_ERR_NVS_NOT_FOUND;
    }
    const auto length = input.tellg();
    if (length < 0) {
        return ESP_FAIL;
    }
    if (output && *size < static_cast<size_t>(length)) {
        return ESP_ERR_NVS_INVALID_LENGTH;
    }
    *size = static_cast<size_t>(length);
    if (output && !input.seekg(0).read(static_cast<char*>(output), length)) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t nvs_find_key(nvs_handle_t handle, const char* key, nvs_type_t* type)
{
    size_t size = 0;
    const auto result = nvs_get_blob(handle, key, nullptr, &size);
    if (result == ESP_OK) {
        *type = NVS_TYPE_BLOB;
    }
    return result;
}

esp_err_t nvs_set_blob(nvs_handle_t id, const char* key, const void* data, size_t size)
{
    auto* handle = find_handle(id);
    if (!handle) {
        return ESP_ERR_NVS_INVALID_HANDLE;
    }
    const auto* bytes = static_cast<const char*>(data);
    handle->pending = PendingWrite{key, std::vector<char>(bytes, bytes + size)};
    return ESP_OK;
}

esp_err_t nvs_erase_key(nvs_handle_t id, const char* key)
{
    auto* handle = find_handle(id);
    if (!handle) {
        return ESP_ERR_NVS_INVALID_HANDLE;
    }
    size_t size = 0;
    const auto result = nvs_get_blob(id, key, nullptr, &size);
    if (result == ESP_OK) {
        handle->pending = PendingWrite{key, std::nullopt};
    }
    return result;
}

esp_err_t nvs_commit(nvs_handle_t id)
{
    auto* handle = find_handle(id);
    if (!handle) {
        return ESP_ERR_NVS_INVALID_HANDLE;
    }
    if (!handle->pending) {
        return ESP_OK;
    }
    auto write = std::move(*handle->pending);
    handle->pending.reset();
    if (handle->directory.empty()) {
        return ESP_OK;
    }

    const auto path = handle->directory / write.key;
    if (write.blob) {
        return write_blob(path, *write.blob);
    }
    std::error_code error;
    fs::remove(path, error);
    return error ? ESP_FAIL : ESP_OK;
}
