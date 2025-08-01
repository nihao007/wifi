#include "co_plist.h"
#include "co_json.h"

#include "coapi_pf_ext.h"
#include "coapi_dev_basic.h"
#include "coapi_funchub.h"
#include "coapi_logger.h"

#include "cos_skills_manager.h"

static co_plist_t *skills_res_exec_handle_list = NULL;
static const char default_active_skill_domain[] = "speech";
static volatile char *g_current_active_skill_domain_p = (char *)default_active_skill_domain;

/**
 * 设定当前活跃skill
 */
const char *cos_skill_current_active_skill_set(char *skill_domain)
{
    g_current_active_skill_domain_p = (char*)default_active_skill_domain;

    if (NULL == skill_domain) {
        return (const char *)(g_current_active_skill_domain_p);
    }
    g_current_active_skill_domain_p = skill_domain;

    xdebug("current active skill: %s", g_current_active_skill_domain_p);
    return (const char *)(g_current_active_skill_domain_p);
}

/**
 * 获得当前活跃skill
 */
const char *cos_skill_current_active_skill_get(void)
{
    return (const char *)(g_current_active_skill_domain_p);
}

/**
 * 重置当前活跃技能为默认skill
 */
const char *cos_skill_current_active_skill_reset(void)
{
    g_current_active_skill_domain_p = (char*)(default_active_skill_domain);
    xdebug("current active skill: %s", g_current_active_skill_domain_p);
    return (const char *)(g_current_active_skill_domain_p);
}

/**
 * skill res 执行句柄注册
 * return：返回-1，出错；返回0，成功
 */
int cos_skill_res_exec_handle_reg(cos_skill_res_exec_handle_t *p_exec_handle)
{
    if (skills_res_exec_handle_list == NULL || p_exec_handle == NULL) {
        return -1;
    }
    co_plist_node_put(skills_res_exec_handle_list, skills_res_exec_handle_list->cnt, (void *)&p_exec_handle, sizeof(cos_skill_res_exec_handle_t *));
    p_exec_handle->has_reg_ok = 1;

    return 0;
}

/**
 * skill res 执行函数匹配
 */
cos_skill_res_exec_func_t cos_skill_res_exec_func_match(char *domain)
{
    int index = 0;
    int co_plist_node_find_by_sq_succ = 0;
    cos_skill_res_exec_handle_t *exec_handle = NULL;
    void *co_plist_node_find_by_sq_res = NULL;

    if (skills_res_exec_handle_list == NULL || domain == NULL) {
        return NULL;
    }

    for (index = 0; index < skills_res_exec_handle_list->cnt; index++) {
        co_plist_node_find_by_sq_res = co_plist_node_find_by_sq(skills_res_exec_handle_list, index, &co_plist_node_find_by_sq_succ);
        if (co_plist_node_find_by_sq_succ == -99 || co_plist_node_find_by_sq_res == NULL) {
            continue;
        }
        co_memcpy(&exec_handle, co_plist_node_find_by_sq_res, sizeof(cos_skill_res_exec_handle_t *));
        if (co_strncmp(exec_handle->p_domain, domain, co_strlen(exec_handle->p_domain)) == 0) {
            return exec_handle->exec_func;
        }
    }

    return NULL;
}

/**
 * skill mid res 执行函数匹配
 */
cos_skill_mid_res_exec_func_t cos_skill_mid_res_exec_func_match(char *domain)
{
    int index = 0;
    int co_plist_node_find_by_sq_succ = 0;
    cos_skill_res_exec_handle_t *exec_handle = NULL;
    void *co_plist_node_find_by_sq_res = NULL;

    if (skills_res_exec_handle_list == NULL || domain == NULL) {
        return NULL;
    }

    for (index = 0; index < skills_res_exec_handle_list->cnt; index++) {
        co_plist_node_find_by_sq_res = co_plist_node_find_by_sq(skills_res_exec_handle_list, index, &co_plist_node_find_by_sq_succ);
        if (co_plist_node_find_by_sq_succ == -99 || co_plist_node_find_by_sq_res == NULL) {
            continue;
        }
        co_memcpy(&exec_handle, co_plist_node_find_by_sq_res, sizeof(cos_skill_res_exec_handle_t *));
        if (co_strncmp(exec_handle->p_domain, domain, co_strlen(exec_handle->p_domain)) == 0) {
            return exec_handle->mid_exec_func;
        }
    }

    return NULL;
}

/**
 * @brief 错误通知函数匹配
 * @param domain
 * @return cos_skill_res_err_notice_func_t
 */
cos_skill_res_err_notice_func_t cos_skill_res_err_notice_func_match(char *domain)
{
    int index = 0;
    int co_plist_node_find_by_sq_succ = 0;
    cos_skill_res_exec_handle_t *exec_handle = NULL;
    void *co_plist_node_find_by_sq_res = NULL;

    if (skills_res_exec_handle_list == NULL || domain == NULL) {
        return NULL;
    }

    for (index = 0; index < skills_res_exec_handle_list->cnt; index++) {
        co_plist_node_find_by_sq_res = co_plist_node_find_by_sq(skills_res_exec_handle_list, index, &co_plist_node_find_by_sq_succ);
        if (co_plist_node_find_by_sq_succ == -99 || co_plist_node_find_by_sq_res == NULL) {
            continue;
        }
        co_memcpy(&exec_handle, co_plist_node_find_by_sq_res, sizeof(cos_skill_res_exec_handle_t *));
        if (co_strncmp(exec_handle->p_domain, domain, co_strlen(exec_handle->p_domain)) == 0) {
            return exec_handle->err_notice_func;
        }
    }
    return NULL;
}

/**
 * skill res 拉取回调函数匹配
 */
cos_skill_res_pull_cbk_t cos_skill_res_pull_cbk_match(char *domain)
{
    int index = 0;
    int co_plist_node_find_by_sq_succ = 0;
    cos_skill_res_exec_handle_t *exec_handle = NULL;
    void *co_plist_node_find_by_sq_res = NULL;

    if (skills_res_exec_handle_list == NULL || domain == NULL) {
        return NULL;
    }

    for (index = 0; index < skills_res_exec_handle_list->cnt; index++) {
        co_plist_node_find_by_sq_res = co_plist_node_find_by_sq(skills_res_exec_handle_list, index, &co_plist_node_find_by_sq_succ);
        if (co_plist_node_find_by_sq_succ == -99 || co_plist_node_find_by_sq_res == NULL) {
            continue;
        }
        co_memcpy(&exec_handle, co_plist_node_find_by_sq_res, sizeof(cos_skill_res_exec_handle_t *));
        if (co_strncmp(exec_handle->p_domain, domain, co_strlen(exec_handle->p_domain)) == 0) {
            return exec_handle->pull_cbk;
        }
    }

    return NULL;
}

/**
 * 技能：
 *      重置云端技能状态
 */
void cos_skill_cloud_status_init(void)
{
    coapi_funchub_start(FUNC_ID_ECI_SKILL_CLDSTARST, NULL);
    return;
}

int cos_skills_manager_init(void)
{

    if (skills_res_exec_handle_list == NULL) {
        skills_res_exec_handle_list = co_plist_init();
    }

    return 0;
}

/**
 * skill cloud 拉起的初始化函数匹配
 */
cos_skills_manager_cloud_skill_init_func_t cos_skills_cloud_skill_init_func_match(char *domain)
{
    (void)(domain);
	xinfo("current ver not support");
	return NULL;
}