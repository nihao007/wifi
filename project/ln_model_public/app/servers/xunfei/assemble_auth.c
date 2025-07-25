
#include <ln_compiler.h>
#include <string.h>
#include <osal/osal.h>
#include <mbedtls/base64.h>
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <debug/log.h>

static int ln_cal_hmac_sha256(const uint8_t *key, uint16_t key_len, const uint8_t *msg, uint16_t msg_len, uint8_t *digest, uint16_t digest_len)
{
    int ret = 0;
    (void)(digest_len);
    mbedtls_md_context_t ctx;
    mbedtls_md_type_t md_type = MBEDTLS_MD_SHA256;
    mbedtls_md_init(&ctx);
    ret = mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(md_type), 1); // 1表示HMAC模式 // 设置HMAC算法
    if (ret != 0) goto exit;
    ret = mbedtls_md_hmac_starts(&ctx, key, key_len);// 初始化HMAC计算
    if (ret != 0) goto exit;
    ret = mbedtls_md_hmac_update(&ctx, msg, msg_len);// 添加消息数据
    if (ret != 0) goto exit;
    ret = mbedtls_md_hmac_finish(&ctx, digest);// 完成HMAC计算
    if (ret != 0) goto exit;
exit:
    mbedtls_md_free(&ctx);
    return ret;
}

// Function to URL encode a string
static void url_encode(const char *src, char *dest, size_t dest_size)
{
    const char *hex = "0123456789ABCDEF";
    size_t i, j = 0;

    for (i = 0; src[i] != '\0' && j < dest_size - 1; i++) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            dest[j++] = c;
        } else if (c == ' ') {
            dest[j++] = '+';  // Encode space as '+'
        } else {
            if (j + 3 >= dest_size) {
                break; // Not enough space
            }
            dest[j++] = '%';
            dest[j++] = hex[c >> 4];
            dest[j++] = hex[c & 15];
        }
    }
    dest[j] = '\0';
}

char *assemble_auth_url(const char *host, const char *path, const char *date, const char *method, const char *api_key, const char *api_secret)
{
    char *buf1 = NULL; int buf1_len = 384;
    char *buf2 = NULL; int buf2_len = 384;
    char date_encode[64] = {0};
    char signature_sha[32] = {0};
    size_t olen = 0;

    buf1 = OS_Malloc(buf1_len + buf2_len);
    buf2 = buf1 + buf1_len;
    if (!buf1)
    {
        LOG(LOG_LVL_ERROR, "Memory allocation failed\n");
        return NULL;
    }
    memset(buf1, 0, buf1_len);
    memset(buf2, 0, buf2_len);

    /* Encoding date */
    url_encode(date, date_encode, sizeof(date_encode));

    /* Assemble signature origin */
    snprintf(buf2, buf2_len, "host: %s\ndate: %s\n%s %s HTTP/1.1", host, date, method, path);

    /* Calculate signature digest */
    ln_cal_hmac_sha256((const uint8_t *)api_secret, strlen(api_secret), (unsigned char *)buf2, strlen(buf2), (uint8_t *)signature_sha, sizeof(signature_sha));

    /* Base64 encode signature digest */
    memset(buf2, 0, buf2_len);
    int ret = mbedtls_base64_encode((unsigned char *)buf2, buf2_len, &olen, (const unsigned char *)signature_sha, sizeof(signature_sha));
    if (ret != 0) {
        LOG(LOG_LVL_ERROR, "Base64 encoding failed %d\n", ret);
        return NULL;
    }

    /* Assemble authorization origin */
    __WNO_RESTRICT__;
    snprintf(buf1, buf1_len, "api_key=\"%s\", algorithm=\"hmac-sha256\", headers=\"host date request-line\", signature=\"%s\"", api_key, buf2);
    __W_DEFAULT__;

    /* Base64 encode authorization origin */
    memset(buf2, 0, buf2_len);
    olen = 0;
    ret = mbedtls_base64_encode((unsigned char *)buf2, buf2_len, &olen, (const unsigned char *)buf1, strlen(buf1));
    if (ret != 0) {
        LOG(LOG_LVL_ERROR, "Base64 encoding failed %d\n", ret);
        return NULL;
    }

    memset(buf1, 0, buf1_len);
    __WNO_RESTRICT__;
    snprintf(buf1, buf1_len, "%s?host=%s&date=%s&authorization=%s", path, host, date_encode, buf2);
    __W_DEFAULT__;
    memset(buf2, 0, buf2_len);

    return buf1;
}
