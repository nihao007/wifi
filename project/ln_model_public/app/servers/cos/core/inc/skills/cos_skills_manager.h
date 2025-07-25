/**
 * @author
 * @brief 技能管理模块，用于提供 管理当前活跃技能、云端技能状态重置 等功能
 * @version 0.1
 * @date 2022-04-27
 * @copyright Copyright (c) 2022
 */
#ifndef __COS_SKILLS_MANAGER_H_
#define __COS_SKILLS_MANAGER_H_

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*cos_skill_res_exec_func_t)(void* arg, int seqid);                         /* 异常，返回 < 0; 正常，返回0；已清理，exter返回1 */
typedef void (*cos_skill_mid_res_exec_func_t)(char* input_str, int str_len, int seqid);
typedef void (*cos_skill_res_err_notice_func_t)(char* info, int type);
typedef void (*cos_skill_res_pull_cbk_t)(void* arg);

/* skill 结果执行句柄 类型 */
typedef struct cos_skill_res_exec_handle_s {
    unsigned char has_reg_ok;                           /* 是否已经注册：0，未注册；1，已注册 */
    char *p_domain;                                     /* 技能ID */
    cos_skill_res_exec_func_t exec_func;                /* 结果执行函数 */
    cos_skill_res_err_notice_func_t err_notice_func;    /* 错误通知函数 */
    cos_skill_res_pull_cbk_t  pull_cbk;                 /* 功能集拉取结果回调*/
    cos_skill_mid_res_exec_func_t mid_exec_func;        /* 中间结果执行函数 */
} cos_skill_res_exec_handle_t;

/* 云端拉起技能初始化 */
typedef char* (*cos_skills_manager_cloud_skill_init_func_t)(void* arg);

/* speech 结果执行句柄 类型 */
typedef struct cos_skills_manager_cloud_skill_init_handle_s {
    char *p_domain;                                             /* 技能ID */
    cos_skills_manager_cloud_skill_init_func_t skill_init_func; /* 云端拉起技能初始化函数 */
} cos_skills_manager_cloud_skill_init_handle_t;

/**
 * speech res 执行句柄注册
 * 
 * return：返回-1，出错；返回0，成功
 */
int cos_skill_res_exec_handle_reg(cos_skill_res_exec_handle_t *p_exec_handle);

/**
 * skill res 执行函数匹配
 */
cos_skill_res_exec_func_t cos_skill_res_exec_func_match(char *domain);

/**
 * skill mid res 执行函数匹配
 */
cos_skill_mid_res_exec_func_t cos_skill_mid_res_exec_func_match(char *domain);

/**
 * @brief 错误通知函数匹配
 * @param domain
 * @return cos_skill_res_err_notice_func_t
 */
cos_skill_res_err_notice_func_t cos_skill_res_err_notice_func_match(char *domain);

/**
 * skill res 拉取回调函数匹配
 */
cos_skill_res_pull_cbk_t cos_skill_res_pull_cbk_match(char *domain);

/**
 * 设定当前活跃技能
 */
const char* cos_skill_current_active_skill_set(char* skill_domain);

/**
 * 获得当前活跃技能
 */
const char *cos_skill_current_active_skill_get(void);

/**
 * 重置当前活跃技能为默认技能
 */
const char* cos_skill_current_active_skill_reset(void);

/* 技能云端状态重置 */
void cos_skill_cloud_status_init(void);

/* 技能管理初始化 */
int cos_skills_manager_init(void);

/**
 * skill cloud 拉起的初始化函数匹配
 */
cos_skills_manager_cloud_skill_init_func_t cos_skills_cloud_skill_init_func_match(char *domain);

#ifdef __cplusplus
} /* "C" */
#endif

#endif