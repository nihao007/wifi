#include <stdarg.h>
#include <string.h>
#include "mcp_core.h"
#include "board_info.h"
#include "common.h"
#include "configuration.h"
#include "ln_utils.h"
#include "osal/osal.h"
#include "utils/debug/ln_assert.h"
#include "utils/debug/log.h"

#define DEFAULT_TOOLCALL_STACK_SIZE 1024
#define MCP_MAX_PROPERTIES_COUNT    6

// 全局工具链表头
mcp_tool_node_t *g_mcp_tool_list = NULL;

// 这些函数在 qiniu_server.c 实现
extern int send_json_mcp_message_alloc(const char *payload, int max_alloc_size);
extern int server_send_abort_speaking(const char *reason);

static int send_mcp_reply_json(int id, cJSON *result)
{
    cJSON *json = cJSON_CreateObject();

    cJSON_AddStringToObject(json, "jsonrpc", "2.0");
    cJSON_AddNumberToObject(json, "id", id);
    cJSON_AddItemToObject(json, "result", result);

    char *json_str = cJSON_PrintUnformatted(json);
    int ret = send_json_mcp_message_alloc(json_str, strlen(json_str) + 128);
    cJSON_free(json_str);
    cJSON_Delete(json);
    return ret;
}

static int send_mcp_reply(int id, const char *result)
{
    const int max_alloc_size = 256;
    char *json_str = OS_Malloc(max_alloc_size);
    if (!json_str)
        RETURN_LOG(LOG_LVL_ERROR, -1, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    snprintf(json_str, max_alloc_size, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":%s}", id, result);
    int ret = send_json_mcp_message_alloc(json_str, max_alloc_size + 64);
    OS_Free(json_str);
    return ret;
}

static int send_mcp_reply_error(int id, const char *message, ...)
{
    va_list args;
    int count = 0;
    const int max_json_len = 256;
    char *json_str = OS_Malloc(max_json_len);
    if (!json_str)
        RETURN_LOG(LOG_LVL_ERROR, -1, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    count += snprintf(json_str, max_json_len, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"error\":{\"message\":\"", id);
    va_start(args, message);
    count += vsnprintf(json_str + count, max_json_len - count, message, args);
    va_end(args);
    strcat(json_str, "\"}}");
    int ret = send_json_mcp_message_alloc(json_str, 256);
    OS_Free(json_str);
    return ret;
}

static mcp_property_t *clone_properties(const mcp_property_t *props,
                                        int *props_count)
{
    int count = 0;
    for (; count < MCP_MAX_PROPERTIES_COUNT && props[count].name != NULL;
         count++) {
    }
    *props_count = count;

    if (count == 0) {
        return NULL;
    }

    mcp_property_t *props_clone = OS_Malloc(count * sizeof(mcp_property_t));
    if (!props_clone)
        RETURN_LOG(LOG_LVL_ERROR, NULL, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    memcpy(props_clone, props, count * sizeof(mcp_property_t));
    return props_clone;
}

static void free_properties(mcp_property_t *props, int props_count)
{
    if (props && props_count > 0) {
        for (int i = 0; i < props_count; i++) {
            mcp_property_t *prop = &props[i];
            if (prop->type == kPropertyTypeString && prop->value.sval &&
                !prop->has_default_value) {
                OS_Free((void *)prop->value.sval);
            }
        }
        OS_Free(props);
    }
}

static cJSON *property_to_json(const mcp_property_t *prop, int *est_size)
{
    cJSON *json = cJSON_CreateObject();
    *est_size += 2;

    if (prop->type == kPropertyTypeBoolean) {
        cJSON_AddStringToObject(json, "type", "boolean");
        *est_size += 17;
        if (prop->has_default_value) {
            cJSON_AddBoolToObject(json, "default", prop->value.bval);
            *est_size += 16;
        }
    } else if (prop->type == kPropertyTypeInteger) {
        cJSON_AddStringToObject(json, "type", "integer");
        *est_size += 17;
        if (prop->has_default_value) {
            cJSON_AddNumberToObject(json, "default", prop->value.ival);
            *est_size += 18;
        }
        if (prop->has_min_value) {
            cJSON_AddNumberToObject(json, "minimum", prop->min_value);
            *est_size += 18;
        }
        if (prop->has_max_value) {
            cJSON_AddNumberToObject(json, "maximum", prop->max_value);
            *est_size += 18;
        }
    } else if (prop->type == kPropertyTypeString) {
        cJSON_AddStringToObject(json, "type", "string");
        *est_size += 16;
        if (prop->has_max_value) {
            cJSON_AddStringToObject(json, "default", prop->value.sval);
            *est_size += strlen(prop->value.sval) + 11;
        }
    }

    return json;
}

static cJSON *property_list_to_json(const mcp_property_t *props, int *est_size)
{
    cJSON *json = cJSON_CreateObject();
    *est_size += 2;

    for (int i = 0; i < MCP_MAX_PROPERTIES_COUNT && props[i].name != NULL; i++) {
        cJSON_AddItemToObject(json, props[i].name, property_to_json(&props[i], est_size));
        *est_size += strlen(props[i].name) + 4;
    }

    return json;
}

static cJSON *mcp_tool_to_json(const mcp_tool_t *tool, int *est_size)
{
    cJSON *json = cJSON_CreateObject();
    *est_size += 2;

    cJSON_AddStringToObject(json, "name", tool->name);
    LOG(LOG_LVL_INFO, "[MCP] tools_name:%s\r\n", tool->name);

    *est_size += strlen(tool->name) + 10;
    cJSON_AddStringToObject(json, "description", tool->description);
    *est_size += strlen(tool->description) + 17;

    cJSON *input_schema = cJSON_CreateObject();
    cJSON_AddStringToObject(input_schema, "type", "object");
    *est_size += 18;

    cJSON_AddItemToObject(input_schema, "properties", property_list_to_json(tool->properties, est_size));
    *est_size += 14;

    cJSON *required_array = cJSON_CreateArray();
    int required_count = 0;
    int size = 2;

    for (int i = 0; i < MCP_MAX_PROPERTIES_COUNT && tool->properties[i].name != NULL; i++) {
        if (!tool->properties[i].has_default_value) {
            cJSON_AddItemToArray(required_array, cJSON_CreateString(tool->properties[i].name));
            size += strlen(tool->properties[i].name) + 4;
            required_count++;
        }
    }

    if (required_count > 0) {
        cJSON_AddItemToObject(input_schema, "required", required_array);
        *est_size += 12 + size;
    } else {
        cJSON_Delete(required_array);
    }

    cJSON_AddItemToObject(json, "inputSchema", input_schema);
    *est_size += 15;

    return json;
}

static void do_mcp_tool_call_post(int id, mcp_tool_t *tool, mcp_property_t *props, int props_count)
{
    cJSON *ret_value = tool->call(props, props_count);
    free_properties(props, props_count);

    if (ret_value == NULL) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: call failed, tool: %s\r\n", tool->name);
        ret_value = cJSON_CreateBool(false);
    }

    cJSON *result = cJSON_CreateObject();
    cJSON *content = cJSON_CreateArray();
    cJSON *text = cJSON_CreateObject();
    cJSON_AddStringToObject(text, "type", "text");

    char *ret_value_str = cJSON_PrintUnformatted(ret_value);
    cJSON_AddStringToObject(text, "text", ret_value_str);
    cJSON_free(ret_value_str);
    cJSON_Delete(ret_value);

    cJSON_AddItemToArray(content, text);
    cJSON_AddItemToObject(result, "content", content);
    cJSON_AddBoolToObject(result, "isError", false);

    send_mcp_reply_json(id, result);
}

typedef struct tool_call_arg {
    int id;
    mcp_tool_t *tool;
    mcp_property_t *props;
    int props_count;
} tool_call_arg_t;

static void mcp_tool_call_task_entry(void *param)
{
    tool_call_arg_t *arg = (tool_call_arg_t *)param;

    do_mcp_tool_call_post(arg->id, arg->tool, arg->props, arg->props_count);

    OS_Free(arg);
    vTaskDelete(NULL);
}

static void do_mcp_tool_call_post_in_task(int id, mcp_tool_t *tool,
                                          mcp_property_t *props,
                                          int props_count, int stack_size)
{
    TaskHandle_t temp_task_handle = NULL;
    tool_call_arg_t *arg = OS_Malloc(sizeof(tool_call_arg_t));
    arg->id = id;
    arg->tool = tool;
    arg->props = props;
    arg->props_count = props_count;

    xTaskCreate(mcp_tool_call_task_entry, "ToolCallTask", stack_size,
                (void *)arg, tskIDLE_PRIORITY + 1, &temp_task_handle);
}

static void do_mcp_tool_call(int id, const char *tool_name,
                             cJSON *tool_arguments, int stack_size)
{
    mcp_tool_t *tool = NULL;
    mcp_tool_node_t *current = g_mcp_tool_list;

    // 查找工具
    while (current) {
        if (strcmp(current->tool.name, tool_name) == 0) {
            tool = &current->tool;
            break;
        }
        current = current->next;
    }

    if (tool == NULL) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: Unknown tool: %s\r\n", tool_name);
        send_mcp_reply_error(id, "Unknown tool: %s", tool_name);
        return;
    }

    if (tool->call == NULL) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: Unimplemented tool: %s\r\n", tool_name);
        send_mcp_reply_error(id, "Unimplemented tool: %s", tool_name);
        return;
    }

    // construct arguments
    int props_count = 0;
    mcp_property_t *props = clone_properties(tool->properties, &props_count);

    for (int i = 0; i < props_count; i++) {
        mcp_property_t *prop = &props[i];
        bool found = false;
        if (cJSON_IsObject(tool_arguments)) {
            cJSON *value = cJSON_GetObjectItem(tool_arguments, prop->name);
            if (prop->type == kPropertyTypeBoolean && cJSON_IsBool(value)) {
                prop->value.bval = (value->valueint == 1);
                found = true;
            } else if (prop->type == kPropertyTypeInteger && cJSON_IsNumber(value)) {
                prop->value.ival = value->valueint;
                found = true;
            } else if (prop->type == kPropertyTypeString && cJSON_IsString(value)) {
                prop->value.sval = OS_Malloc(strlen(value->valuestring) + 1);
                strcpy((char *)prop->value.sval, value->valuestring);
                // mark this to free the memory
                prop->has_default_value = false;
                found = true;
            }
        }

        if (!prop->has_default_value && !found) {
            LOG(LOG_LVL_ERROR, "[MCP] tools/call: Missing valid argument: %s\r\n", prop->name);
            send_mcp_reply_error(id, "Missing valid argument: %s", prop->name);
            free_properties(props, props_count);
            return;
        }
    }

    if (tool->call_in_task)
        do_mcp_tool_call_post_in_task(id, tool, props, props_count, stack_size);
    else
        do_mcp_tool_call_post(id, tool, props, props_count);
}

static void get_tools_list(int id, const char *cursor)
{
    mcp_tool_node_t *current = g_mcp_tool_list;

    // 跳过 cursor 前的部分（分页）
    if (cursor) {
        while (current && strcmp(current->tool.name, cursor) != 0) {
            current = current->next;
        }
        if (current) current = current->next; // skip the cursor item
    }

    cJSON *json_list = cJSON_CreateArray();
    const char *next_cursor = NULL;
    const int max_json_len = 4000;
    int estimated_size = 0;

    while (current) {
        int est_size = 0;
        cJSON *item = mcp_tool_to_json(&current->tool, &est_size);

        if (estimated_size + est_size + 256 > max_json_len) {
            next_cursor = current->tool.name;
            cJSON_Delete(item);
            break;
        }

        cJSON_AddItemToArray(json_list, item);
        estimated_size += est_size;
        current = current->next;
    }

    if (cJSON_GetArraySize(json_list) == 0 && next_cursor != NULL) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/list: Failed to add tool %s because of payload size limit\r\n", next_cursor);
        send_mcp_reply_error(id, "Failed to add tool %s because of payload size limit", next_cursor);
        cJSON_Delete(json_list);
        return;
    }

    cJSON *result = cJSON_CreateObject();
    cJSON_AddItemToObject(result, "tools", json_list);
    if (next_cursor) cJSON_AddStringToObject(result, "nextCursor", next_cursor);

    send_mcp_reply_json(id, result);
}

static void parse_capabilities(cJSON *capabilities)
{
    LN_UNUSED(capabilities);
    // LOG(LOG_LVL_INFO, "capabilities %s\r\n", capabilities->valuestring);
}

static int parse_json_mcp_initialize(int id, cJSON *params)
{
    if (cJSON_IsObject(params)) {
        cJSON *capabilities = cJSON_GetObjectItem(params, "capabilities");
        if (cJSON_IsObject(capabilities)) {
            parse_capabilities(capabilities);
        }
    }

#define MESSAGE_STR                                                          \
    "{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{\"tools\":{}},"   \
    "\"serverInfo\":{\"name\":\"" BOARD_NAME "\",\"version\":\"" APP_VERSION \
    "\"}}"

    return send_mcp_reply(id, MESSAGE_STR);
#undef MESSAGE_STR
}

static int parse_json_mcp_tool_list(int id, cJSON *params)
{
    const char *cursor_str = NULL;
    cJSON *cursor = NULL;
    if (params != NULL) {
        cursor = cJSON_GetObjectItem(params, "cursor");
        if (cJSON_IsString(cursor)) {
            cursor_str = cursor->valuestring;
        }
    }

    get_tools_list(id, cursor_str);
    return 0;
}

static int parse_json_mcp_tool_call(int id, cJSON *params)
{
    if (!cJSON_IsObject(params)) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: Missing params\r\n");
        send_mcp_reply_error(id, "Missing params");
        return -1;
    }
    cJSON *tool_name = cJSON_GetObjectItem(params, "name");
    if (!cJSON_IsString(tool_name)) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: Missing name\r\n");
        send_mcp_reply_error(id, "Missing name");
        return -1;
    }
    cJSON *tool_arguments = cJSON_GetObjectItem(params, "arguments");
    if (tool_arguments != NULL && !cJSON_IsObject(tool_arguments)) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: Invalid arguments\r\n");
        send_mcp_reply_error(id, "Invalid arguments");
        return -1;
    }
    cJSON *stack_size = cJSON_GetObjectItem(params, "stackSize");
    if (stack_size != NULL && !cJSON_IsNumber(stack_size)) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: Invalid stackSize\r\n");
        send_mcp_reply_error(id, "Invalid stackSize");
        return -1;
    }

    do_mcp_tool_call(id, tool_name->valuestring, tool_arguments,
                     stack_size ? stack_size->valueint : DEFAULT_TOOLCALL_STACK_SIZE);
    return 0;
}

static int parse_json_mcp_payload(cJSON *json)
{
    // Check JSONRPC version
    cJSON *version = cJSON_GetObjectItem(json, "jsonrpc");
    if (version == NULL || !cJSON_IsString(version) ||
        strcmp(version->valuestring, "2.0") != 0) {
        LOG(LOG_LVL_ERROR, "[MCP] Invalid JSONRPC version: %s\r\n",
            version ? version->valuestring : "null");
        return -1;
    }

    // Check method
    cJSON *method = cJSON_GetObjectItem(json, "method");
    if (method == NULL || !cJSON_IsString(method)) {
        LOG(LOG_LVL_ERROR, "[MCP] Missing method\r\n");
        return -1;
    }

    const char *method_str = method->valuestring;
    if (strstr(method_str, "notifications") == method_str) {
        return 0;
    }

    // Check params
    cJSON *params = cJSON_GetObjectItem(json, "params");
    if (params != NULL && !cJSON_IsObject(params)) {
        LOG(LOG_LVL_ERROR, "[MCP] Invalid params for method: %s\r\n",
            method_str);
        return -1;
    }

    cJSON *id = cJSON_GetObjectItem(json, "id");
    if (id == NULL || !cJSON_IsNumber(id)) {
        LOG(LOG_LVL_ERROR, "[MCP] Invalid id for method: %s\r\n", method_str);
        return -1;
    }
    int id_int = id->valueint;

    LOG(LOG_LVL_INFO, "[MCP] mcp method id : %d\r\n", id_int);

    if (strcmp(method_str, "initialize") == 0) {
        return parse_json_mcp_initialize(id_int, params);
    } else if (strcmp(method_str, "tools/list") == 0) {
        return parse_json_mcp_tool_list(id_int, params);
    } else if (strcmp(method_str, "tools/call") == 0) {
        return parse_json_mcp_tool_call(id_int, params);
    } else {
        LOG(LOG_LVL_WARN, "[MCP] Unhandled mcp method: %s\r\n", method_str);
        send_mcp_reply_error(id_int, "Method not implemented: %s", method_str);
    }

    return 0;
}

int mcp_core_parse_json(cJSON *json)
{
    cJSON *payload = cJSON_GetObjectItem(json, "payload");
    if (cJSON_IsObject(payload)) {
        return parse_json_mcp_payload(payload);
    }
    return 0;
}

int mcp_core_register_tool(const mcp_tool_t *tool)
{
    if (!tool || !tool->name) {
        LOG(LOG_LVL_ERROR, "[MCP] Invalid tool registration\r\n");
        return -1;
    }

    mcp_tool_node_t *node = OS_Malloc(sizeof(mcp_tool_node_t));
    if (!node) {
        LOG(LOG_LVL_ERROR, "[MCP] Failed to allocate memory for tool node\r\n");
        return -1;
    }

    memcpy(&node->tool, tool, sizeof(mcp_tool_t));
    node->next = g_mcp_tool_list;
    g_mcp_tool_list = node;

    LOG(LOG_LVL_INFO, "[MCP] Registered tool: %s\r\n", tool->name);
    return 0;
}

void mcp_core_unregister_all_tools(void)
{
    mcp_tool_node_t *current = g_mcp_tool_list;
    while (current) {
        mcp_tool_node_t *tmp = current;
        current = current->next;
        OS_Free(tmp);
    }
    g_mcp_tool_list = NULL;
}
