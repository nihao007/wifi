#include "iwo/hmac_mgmt.h"
#include "hal/hal_flash.h"
#include "mbedtls/md.h"
#include "mbedtls/sha256.h"
#include "osal/osal.h"

static uint32_t g_ser_num_xor = 0x59A9635C;
static uint32_t g_lic_key_xor = 0xA6569CA3;

#define SERIAL_NUM_OFFSET (1024 - 65) // 960~991
#define LIC_KEY_OFFSET (1024 - 33) // 992~1023

static inline int ln_cal_hamc_sha256(const uint8_t *key, uint16_t key_len, const uint8_t *msg, uint16_t msg_len, uint8_t *digest, uint16_t digest_len) {
    int ret = 0;
    (void)(digest_len);
    mbedtls_md_context_t ctx;
    mbedtls_md_type_t md_type = MBEDTLS_MD_SHA256;
    mbedtls_md_init(&ctx);
    ret = mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(md_type), 1); // 1表示HMAC模式 // 设置HMAC算法
    if (ret != 0)
        goto exit;
    ret = mbedtls_md_hmac_starts(&ctx, key, key_len); // 初始化HMAC计算
    if (ret != 0)
        goto exit;
    ret = mbedtls_md_hmac_update(&ctx, msg, msg_len); // 添加消息数据
    if (ret != 0)
        goto exit;
    ret = mbedtls_md_hmac_finish(&ctx, digest); // 完成HMAC计算
    if (ret != 0)
        goto exit;
exit:
    mbedtls_md_free(&ctx);
    return ret;
}

void ln_set_serial_number(char *serial_number) {
    uint32_t _xor[8] = {0};
    memcpy((char *)_xor, serial_number, 32);
    for (int8_t i = 0; i < 8; i++) _xor[i] ^= g_ser_num_xor;
    hal_flash_security_area_program(SERIAL_NUM_OFFSET, 32, (uint8_t *)_xor);
}

void ln_set_license_key(char *license_key) {
    uint32_t _xor[8] = {0};
    memcpy((char *)_xor, license_key, 32);
    for (int8_t i = 0; i < 8; i++) _xor[i] ^= g_lic_key_xor;
    hal_flash_security_area_program(LIC_KEY_OFFSET, 32, (uint8_t *)_xor);
}

char *ln_get_serial_number(void) {
    static uint32_t _xor[8 + 1] = {0};
    memset(_xor, 0, sizeof(_xor));
    hal_flash_security_area_read(SERIAL_NUM_OFFSET, 32, (uint8_t *)_xor);
    for (int8_t i = 0; i < 8; i++) _xor[i] ^= g_ser_num_xor;
    return (char *)_xor;
}

char *ln_get_license_key(void) {
    static uint32_t _xor[8 + 1] = {0};
    memset(_xor, 0, sizeof(_xor));
    hal_flash_security_area_read(LIC_KEY_OFFSET, 32, (uint8_t *)_xor);
    for (int8_t i = 0; i < 8; i++) _xor[i] ^= g_lic_key_xor;
    return (char *)_xor;
}

bool is_license_key_valid(void) {
    uint8_t tmp[32] = {0};
    hal_flash_security_area_read(LIC_KEY_OFFSET, 32, tmp);
    for (unsigned int i = 0; i < sizeof(tmp); i++)
        if (tmp[i] != 0xFF)
            return true;
    return false;
}

int ln_hmac_calculate(uint8_t *act_challenge, uint16_t len, uint8_t *hmac_result) {
    char *license_key = ln_get_license_key();
    return ln_cal_hamc_sha256((const uint8_t *)license_key, 32, (const uint8_t *)act_challenge, len, hmac_result, 64);
}
