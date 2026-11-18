// main/app_store.c —— NVS 薄封装,见 app_store.h。
// 命名空间沿用 "focus_app"(与番茄专注分支同源,Key 不同不冲突)。
#include "app_store.h"

#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "app_store";
static const char *NS = "focus_app";
static const char *KEY_CLOCK = "clock";
static const char *KEY_API = "glm_key";
static const char *KEY_QUOTA = "glm_quota";
static const char *KEY_SYNC_TOKEN = "sync_token";
static const char *KEY_FOCUS_BUF = "focus_buf";
static const char *KEY_FOCUS_DAILY = "focus_daily";

bool app_store_init(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS 需要重建(擦除默认分区后重试): %s", esp_err_to_name(err));
        esp_err_t erase_err = nvs_flash_erase();
        if (erase_err != ESP_OK) {
            ESP_LOGE(TAG, "NVS 擦除失败: %s", esp_err_to_name(erase_err));
            return false;
        }
        err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS 初始化失败: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

bool app_store_load_clock(uint64_t *wall_epoch, uint64_t *saved_boot_ms) {
    nvs_handle_t handle;
    if (nvs_open(NS, NVS_READONLY, &handle) != ESP_OK) return false;
    uint8_t buf[16];
    size_t len = sizeof(buf);
    esp_err_t err = nvs_get_blob(handle, KEY_CLOCK, buf, &len);
    nvs_close(handle);
    if (err != ESP_OK || len != sizeof(buf)) return false;
    uint64_t epoch, boot_ms;
    memcpy(&epoch, buf, 8);
    memcpy(&boot_ms, buf + 8, 8);
    if (epoch == 0) return false;
    if (wall_epoch) *wall_epoch = epoch;
    if (saved_boot_ms) *saved_boot_ms = boot_ms;
    return true;
}

int app_store_save_clock(uint64_t wall_epoch, uint64_t saved_boot_ms) {
    uint8_t buf[16];
    memcpy(buf, &wall_epoch, 8);
    memcpy(buf + 8, &saved_boot_ms, 8);
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, KEY_CLOCK, buf, sizeof(buf));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "时钟续存失败: %s", esp_err_to_name(err));
    }
    return err;
}

bool app_store_load_key(char *buf, size_t len) {
    if (!buf || len < 2) return false;
    nvs_handle_t handle;
    if (nvs_open(NS, NVS_READONLY, &handle) != ESP_OK) return false;
    size_t size = len;
    esp_err_t err = nvs_get_str(handle, KEY_API, buf, &size);
    nvs_close(handle);
    return err == ESP_OK && buf[0] != 0;
}

int app_store_save_key(const char *key) {
    if (!key || !key[0]) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_str(handle, KEY_API, key);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Key 保存失败: %s", esp_err_to_name(err));
    }
    return err;
}

bool app_store_has_key(void) {
    nvs_handle_t handle;
    if (nvs_open(NS, NVS_READONLY, &handle) != ESP_OK) return false;
    size_t size = 0;
    esp_err_t err = nvs_get_str(handle, KEY_API, NULL, &size);
    nvs_close(handle);
    return err == ESP_OK && size > 1;    // size 含 NUL;>1 即非空串
}

// 快照按内存布局整块存取:同版本固件读写,字段增减由 size 校验兜底。
bool app_store_load_quota(quota_data_t *out, uint64_t *saved_wall_sec) {
    nvs_handle_t handle;
    if (nvs_open(NS, NVS_READONLY, &handle) != ESP_OK) return false;
    uint8_t buf[sizeof(quota_data_t) + 8];
    size_t len = sizeof(buf);
    esp_err_t err = nvs_get_blob(handle, KEY_QUOTA, buf, &len);
    nvs_close(handle);
    if (err != ESP_OK || len != sizeof(buf)) return false;
    memcpy(out, buf, sizeof(*out));
    memcpy(saved_wall_sec, buf + sizeof(*out), 8);
    return out->valid;
}

bool app_store_load_sync_token(char *buf, size_t len) {
    if (!buf || len < 2) return false;
    nvs_handle_t handle;
    if (nvs_open(NS, NVS_READONLY, &handle) != ESP_OK) return false;
    size_t size = len;
    esp_err_t err = nvs_get_str(handle, KEY_SYNC_TOKEN, buf, &size);
    nvs_close(handle);
    return err == ESP_OK && buf[0] != 0;
}

int app_store_save_sync_token(const char *token) {
    if (!token || !token[0]) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &handle);
    if (err != ESP_OK) return (int)err;
    err = nvs_set_str(handle, KEY_SYNC_TOKEN, token);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "同步 token 写入失败: %s", esp_err_to_name(err));
    }
    return (int)err;
}

bool app_store_load_focus_buf(focus_store_t *s) {
    focus_store_init(s);
    // 4.8KB blob 不放栈上(主任务栈仅 3.5KB),堆上临时分配。
    uint8_t *buf = malloc(FOCUS_STORE_BLOB_SIZE);
    if (!buf) {
        ESP_LOGW(TAG, "会话缓冲载入内存不足");
        return false;
    }
    nvs_handle_t handle;
    if (nvs_open(NS, NVS_READONLY, &handle) != ESP_OK) {
        free(buf);
        return false;
    }
    size_t len = FOCUS_STORE_BLOB_SIZE;
    esp_err_t err = nvs_get_blob(handle, KEY_FOCUS_BUF, buf, &len);
    nvs_close(handle);
    if (err == ESP_OK) focus_store_deserialize(s, buf, len);
    free(buf);
    return err == ESP_OK && s->count > 0;
}

int app_store_save_focus_buf(const focus_store_t *s) {
    uint8_t *buf = malloc(FOCUS_STORE_BLOB_SIZE);
    if (!buf) {
        ESP_LOGW(TAG, "会话缓冲保存内存不足");
        return (int)ESP_ERR_NO_MEM;
    }
    size_t len = focus_store_serialize(s, buf, FOCUS_STORE_BLOB_SIZE);
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &handle);
    if (err == ESP_OK && len > 0) {
        err = nvs_set_blob(handle, KEY_FOCUS_BUF, buf, len);
        if (err == ESP_OK) err = nvs_commit(handle);
    }
    nvs_close(handle);
    free(buf);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "会话缓冲写入失败: %s", esp_err_to_name(err));
    }
    return (int)err;
}

int app_store_save_quota(const quota_data_t *d, uint64_t wall_sec) {
    if (!d || !d->valid) return ESP_ERR_INVALID_ARG;
    uint8_t buf[sizeof(quota_data_t) + 8];
    memcpy(buf, d, sizeof(*d));
    memcpy(buf + sizeof(*d), &wall_sec, 8);
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, KEY_QUOTA, buf, sizeof(buf));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "配额快照写入失败: %s", esp_err_to_name(err));
    }
    return err;
}

// 按日计数 blob:u16 day + u16 count,4 字节定长。
bool app_store_load_focus_daily(focus_daily_t *d) {
    focus_daily_init(d);
    nvs_handle_t handle;
    if (nvs_open(NS, NVS_READONLY, &handle) != ESP_OK) return false;
    uint8_t buf[4];
    size_t len = sizeof(buf);
    esp_err_t err = nvs_get_blob(handle, KEY_FOCUS_DAILY, buf, &len);
    nvs_close(handle);
    if (err != ESP_OK || len != sizeof(buf)) return false;
    d->day = (uint16_t)(buf[0] | (buf[1] << 8));
    d->count = (uint16_t)(buf[2] | (buf[3] << 8));
    return d->day != 0;      // day=0 是未初始化脏数据
}

int app_store_save_focus_daily(const focus_daily_t *d) {
    uint8_t buf[4];
    buf[0] = (uint8_t)d->day;
    buf[1] = (uint8_t)(d->day >> 8);
    buf[2] = (uint8_t)d->count;
    buf[3] = (uint8_t)(d->count >> 8);
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, KEY_FOCUS_DAILY, buf, sizeof(buf));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "按日计数写入失败: %s", esp_err_to_name(err));
    }
    return err;
}
