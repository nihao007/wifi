#include "ln_kv_api.h"
#include "setting.h"

int setting_init(void)
{
    /* kv is initialized at startup */
    return 0;
}

int setting_deinit(void)
{
    return 0;
}

int setting_get_blob(const char *key, uint8_t *value, int size)
{
    size_t v_len = 0;
    int ret = ln_kv_get(key, value, size, &v_len);
    if (ret != KV_ERR_NONE) {
        return 0;
    } 
    return v_len;
}

int setting_set_blob(const char *key, uint8_t *value, int size)
{
    int ret = ln_kv_set(key, value, size);
    if (ret != KV_ERR_NONE) {
        return 0;
    }
    return size;
}

int setting_erase(const char *key)
{
    return ln_kv_del(key);
}
