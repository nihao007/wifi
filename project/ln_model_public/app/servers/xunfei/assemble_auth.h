#ifndef __ASSEMBLE_AUTH_H
#define __ASSEMBLE_AUTH_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 组装鉴权URL
 * 
 * @param host 主机名
 * @param path 路径
 * @param date 日期 e.g. "Tue, 24 Jun 2025 08:39:33 GMT"
 * @param method 方法 e.g. "GET"
 * @param api_key API密钥
 * @param api_secret API密钥
 * 
 * @note 返回的URL需要OS_Free释放
 */
char *assemble_auth_url(const char *host, const char *path, const char *date, const char *method, const char *api_key, const char *api_secret);

#ifdef __cplusplus
}
#endif

#endif /* __ASSEMBLE_AUTH_H */
