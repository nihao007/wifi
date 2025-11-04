#ifndef __MCP_CORE_H__
#define __MCP_CORE_H__

#include <stdbool.h>

#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

enum PropertyType {
    kPropertyTypeBoolean,
    kPropertyTypeInteger,
    kPropertyTypeString
};

typedef struct mcp_property {
    const char *name;
    int type;
    bool has_default_value;
    bool has_min_value;
    bool has_max_value;
    union {
        int ival;
        bool bval;
        const char *sval;
    } value;
    int min_value;
    int max_value;
} mcp_property_t;

typedef cJSON *(*mcp_tool_call_t)(mcp_property_t *args, int args_count);

// 工具管理
typedef struct mcp_tool {
    const char *name;               // 工具名字符串
    const char *description;        // 描述功能的提示词字符串
    mcp_tool_call_t call;           // 返回值必须是 cJSON 类型
    bool call_in_task;              // 表示是否要在独立任务执行，如果函数里有时间比较长的阻塞调用，或者需要较长的执行时间，得到结果才能回报服务器，建议设置为 true
    mcp_property_t properties[6];   // 最多6个属性
} mcp_tool_t;

// 工具节点结构体
typedef struct mcp_tool_node {
    mcp_tool_t tool;
    struct mcp_tool_node *next;
} mcp_tool_node_t;

// 全局工具链表头
extern mcp_tool_node_t *g_mcp_tool_list;

// 注册工具函数
int mcp_core_register_tool(const mcp_tool_t *tool);

// 注销所有工具（可选）
void mcp_core_unregister_all_tools(void);

// JSON parsing interface
int mcp_core_parse_json(cJSON *json);

#ifdef __cplusplus
}
#endif

#endif  // __MCP_CORE_H__
