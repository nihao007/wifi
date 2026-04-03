#include "mcp.h"
#include "utils/debug/log.h"
#include "utils/debug/ln_assert.h"
#include "osal/osal.h"
#include "ln_utils.h"
#include "board_info.h"
#include "mqtt_client.h"
#include "common.h"
#include "configuration.h"
#include <string.h>
#include <stdarg.h>

static cJSON * mcp_tool_handle_get_device_status(mcp_property_t *args, int args_count);
static cJSON * mcp_tool_handle_set_volume(mcp_property_t *args, int args_count);

static void (*_on_volume_changed)(int);

#define DEFAULT_TOOLCALL_STACK_SIZE 1024

#define MCP_MAX_PROPERTIES_COUNT 6


typedef struct mcp_tool {
    const char *name;
    const char *description;
    mcp_tool_call_t call;
    bool call_in_task; // to avoid blocking, optional
    mcp_property_t properties[MCP_MAX_PROPERTIES_COUNT];
} mcp_tool_t;

/*
mcp tools 定义在 BSS 数据段，不能动态添加
name, description, sval 等字符串不能动态分配，请使用静态字符串

mcp_tool_call_t 的返回值必须是 cJSON 类型
如果返回bool 或 string 等，要转为 cJSON， 比如 cJSON_CreateBool(...)

也可以返回NULL, 将自动转为 JSON_False

call_in_task 表示是否要在独立任务执行
如果函数里有时间比较长的阻塞调用，或者需要较长的执行时间，得到结果才能回报服务器，建议设置为 true

*/

static mcp_tool_t mcp_tools[] = {
    {
        .name = "self.get_device_status",
        .description =
            "功能：获取硬件设备的实时状态信息。\n"
            "用途：用于在执行设置类操作前，确认设备当前状态。\n"
            "\n"
            "【功能说明】\n"
            "1. 状态查询：返回硬件组件的当前运行参数。\n"
            "   例如：音频扬声器的当前音量等级。\n"
            "2. 控制前置检查：在执行设置操作（如调节音量）前，"
            "   先调用本工具以获取当前状态，确保操作合理。\n"
            "\n"
            "【参数说明】\n"
            "- 无参数。\n"
            "\n"
            "【返回值】\n"
            "- 返回 JSON 对象，包含设备实时状态数据。\n"
            "  示例：{\"audio_speaker\": {\"volume\": 70}}\n"
            "  其中 volume 表示当前音量。\n"
            "\n"
            "【注意事项】\n"
            "- 本工具仅用于读取状态，不会修改任何设置。\n"
            "- 建议在执行设置类操作前，先调用本工具。",
        .call = mcp_tool_handle_get_device_status,
        .call_in_task = false
    },
    {
        .name = "self.audio_speaker.set_volume",
        .description =
            "功能：设置音频扬声器的音量。\n"
            "\n"
            "【参数说明】\n"
            "- volume (整数)：目标音量值。\n"
            "  - 有效范围：10 ~ 100。\n"
            "  - 步进规则：以 10 为增量单位，系统自动向下取整到最接近的 10。\n"
            "    例如：输入 34 或 36 → 实际设置为 30；输入 95 → 实际设置为 90。\n"
            "  - 超出范围的值将导致调用失败。\n"
            "\n"
            "【前置条件】\n"
            "- 必须已知当前设备状态。\n"
            "- 若当前音量未知，应先调用 `self.get_device_status` 获取状态，然后再调用此工具。\n"
            "\n"
            "【行为说明】\n"
            "- 成功调用后，扬声器音量将被设置为按规则计算后的值。",
        .call = mcp_tool_handle_set_volume,
        .call_in_task = false,
        .properties = {
            {
                .name = "volume",
                .type = kPropertyTypeInteger,
                .has_min_value = true,
                .min_value = 10,
                .has_max_value = true,
                .max_value = 100
            }
        }
    },
    {
        .name = NULL
    }
};


static int send_mcp_reply_json(int id, cJSON *result) {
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

static int send_mcp_reply(int id, const char *result) {
    const int max_alloc_size = 256;
    char *json_str = OS_Malloc(max_alloc_size);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    snprintf(json_str, max_alloc_size, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":%s}", id, result);
    int ret =  send_json_mcp_message_alloc(json_str, max_alloc_size + 64);
    OS_Free(json_str);
    return ret;
}

static int send_mcp_reply_error(int id, const char * message, ...) {
    va_list args;
    int count = 0;
    const int max_json_len = 256;
    char *json_str = OS_Malloc(max_json_len);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    count += snprintf(json_str, max_json_len, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"error\":{\"message\":\"", id);
    va_start(args, message);
    count += vsnprintf(json_str + count, max_json_len - count, message, args);
    va_end(args);
    strcat(json_str, "\"}}");
    int ret = send_json_mcp_message_alloc(json_str, 256);
    OS_Free(json_str);
    return ret;
}


static mcp_property_t * clone_properties(const mcp_property_t *props, int *props_count) {
    int count = 0;
    for (; count < MCP_MAX_PROPERTIES_COUNT && props[count].name != NULL; count++) {}
    *props_count = count;

    if (count == 0) {
        return NULL;
    }

    mcp_property_t *props_clone = OS_Malloc(count * sizeof(mcp_property_t));
    if (!props_clone) RETURN_LOG(LOG_LVL_ERROR, NULL, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    memcpy(props_clone, props, count * sizeof(mcp_property_t));
    return props_clone;
}

static void free_properties(mcp_property_t * props, int props_count) {
    if (props && props_count > 0) {
        for (int i = 0; i < props_count; i++) {
            mcp_property_t *prop = &props[i];
            if (prop->type == kPropertyTypeString && prop->value.sval && !prop->has_default_value) {
                OS_Free((void*)prop->value.sval);
            }
        }
        OS_Free(props);
    }
}


static cJSON * mcp_tool_handle_get_device_status(mcp_property_t *args, int args_count) {
    LN_UNUSED(args);
    LN_UNUSED(args_count);

    cJSON *json = cJSON_CreateObject();

    cJSON *json_spk = cJSON_CreateObject();
    cJSON_AddNumberToObject(json_spk, "volume", CFG.sbot.volume);
    LOG(LOG_LVL_INFO, "Get current volume:%d\n", CFG.sbot.volume);
    cJSON_AddItemToObject(json, "audio_speaker", json_spk);

    //"{"
    //      "\"audio_speaker\": {"
    //          "\"volume\": 70"
    //      "}"
    // "}");
    return json;
}

static cJSON * mcp_tool_handle_set_volume(mcp_property_t *args, int args_count) {
    for (int i = 0; i < args_count; i++) {
        mcp_property_t *prop = &args[i];
        if (strcmp(prop->name, "volume") == 0 && prop->type == kPropertyTypeInteger) {
            int value = prop->value.ival;
            LOG(LOG_LVL_INFO, "[MCP] change volume to %d\r\n", value);
            if (_on_volume_changed) _on_volume_changed(value);
            return cJSON_CreateBool(true);
        }
    }
    return cJSON_CreateBool(false);
}

static cJSON * property_to_json(const mcp_property_t *prop, int *est_size) {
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

static cJSON * property_list_to_json(const mcp_property_t *props, int *est_size) {
    cJSON *json = cJSON_CreateObject();
    *est_size += 2;

    for (int i = 0; i < MCP_MAX_PROPERTIES_COUNT && props[i].name != NULL; i++) {
        cJSON_AddItemToObject(json, props[i].name, property_to_json(&props[i], est_size));
        *est_size += strlen(props[i].name) + 4;
    }

    return json;
}

static cJSON * mcp_tool_to_json(const mcp_tool_t *tool, int *est_size) {
    cJSON *json = cJSON_CreateObject();
    *est_size += 2;

    cJSON_AddStringToObject(json, "name", tool->name);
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


static void do_mcp_tool_call_post(int id, mcp_tool_t *tool, mcp_property_t *props, int props_count) {
    cJSON *ret_value = tool->call(props, props_count);
    free_properties(props, props_count);

    if (ret_value == NULL) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: call failed, tool: %s\r\n", tool->name);
        ret_value = cJSON_CreateBool(false);
    }

    cJSON* result = cJSON_CreateObject();
    cJSON* content = cJSON_CreateArray();
    cJSON* text = cJSON_CreateObject();
    cJSON_AddStringToObject(text, "type", "text");

    char* ret_value_str = cJSON_PrintUnformatted(ret_value);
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

static void mcp_tool_call_task_entry(void *param) {
    tool_call_arg_t *arg = (tool_call_arg_t *)param;

    do_mcp_tool_call_post(arg->id, arg->tool, arg->props, arg->props_count);

    OS_Free(arg);
    vTaskDelete(NULL);
}

static void do_mcp_tool_call_post_in_task(int id, mcp_tool_t *tool, mcp_property_t *props, int props_count, int stack_size) {
    TaskHandle_t temp_task_handle = NULL;
    tool_call_arg_t *arg = OS_Malloc(sizeof(tool_call_arg_t));
    arg->id = id;
    arg->tool = tool;
    arg->props = props;
    arg->props_count = props_count;

    xTaskCreate(
        mcp_tool_call_task_entry,
        "ToolCallTask",
        stack_size,
        (void*)arg,
        tskIDLE_PRIORITY + 1,
        &temp_task_handle
    );
}

static void do_mcp_tool_call(int id, const char *tool_name, cJSON *tool_arguments, int stack_size) {
    mcp_tool_t *tool = NULL;
    for (int i = 0; mcp_tools[i].name != NULL; i++) {
        if (strcmp(mcp_tools[i].name, tool_name) == 0) {
            tool = &mcp_tools[i];
            break;
        }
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
            cJSON * value = cJSON_GetObjectItem(tool_arguments, prop->name);
            if (prop->type == kPropertyTypeBoolean && cJSON_IsBool(value)) {
                prop->value.bval = (value->valueint == 1);
                found = true;
            } else if (prop->type == kPropertyTypeInteger && cJSON_IsNumber(value)) {
                prop->value.ival = value->valueint;
                found = true;
            } else if (prop->type == kPropertyTypeString && cJSON_IsString(value)) {
                prop->value.sval = OS_Malloc(strlen(value->valuestring) + 1);
                strcpy((char*)prop->value.sval, value->valuestring);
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

static void get_tools_list(int id, const char* cursor) {
    int i = 0;

    if (cursor) {
        for (; mcp_tools[i].name != NULL; i++) {
            if (strcmp(mcp_tools[i].name, cursor) == 0) {
                break;
            }
        }
    }

    cJSON *json_list = cJSON_CreateArray();

    const char *next_cursor = NULL;
    const int max_json_len = 4000;
    int estimated_size = 0;

    for (; mcp_tools[i].name != NULL; i++) {
        int est_size = 0;
        cJSON * item = mcp_tool_to_json(&mcp_tools[i], &est_size);

        if (estimated_size + est_size + 256 > max_json_len) {
            next_cursor = mcp_tools[i].name;
            cJSON_Delete(item);
            break;
        }
        cJSON_AddItemToArray(json_list, item);
        estimated_size += est_size;
    }

    if (cJSON_GetArraySize(json_list) == 0 && next_cursor != NULL) {
        // 如果没有添加任何tool，返回错误
        LOG(LOG_LVL_ERROR, "[MCP] tools/list: Failed to add tool %s because of payload size limit\r\n", next_cursor);
        send_mcp_reply_error(id, "Failed to add tool %s because of payload size limit", next_cursor);
        cJSON_Delete(json_list);
        return;
    }

    cJSON *result = cJSON_CreateObject();
    cJSON_AddItemToObject(result, "tools", json_list);
    if (next_cursor)
        cJSON_AddStringToObject(result, "nextCursor", next_cursor);

    send_mcp_reply_json(id, result);
}

static void parse_capabilities(cJSON * capabilities) {
  LN_UNUSED(capabilities);
}

static int parse_json_mcp_initialize(int id, cJSON * params) {
    if (cJSON_IsObject(params)) {
        cJSON * capabilities = cJSON_GetObjectItem(params, "capabilities");
        if (cJSON_IsObject(capabilities)) {
            parse_capabilities(capabilities);
        }
    }

#define MESSAGE_STR \
    "{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"" BOARD_NAME "\",\"version\":\"" APP_VERSION "\"}}"

    return send_mcp_reply(id, MESSAGE_STR);
#undef MESSAGE_STR
}

static int parse_json_mcp_tool_list(int id, cJSON * params) {
    const char * cursor_str = NULL;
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

static int parse_json_mcp_tool_call(int id, cJSON * params) {
    if (!cJSON_IsObject(params)) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: Missing params\r\n");
        send_mcp_reply_error(id, "Missing params");
        return -1;
    }
    cJSON * tool_name = cJSON_GetObjectItem(params, "name");
    if (!cJSON_IsString(tool_name)) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: Missing name\r\n");
        send_mcp_reply_error(id, "Missing name");
        return -1;
    }
    cJSON * tool_arguments = cJSON_GetObjectItem(params, "arguments");
        if (tool_arguments != NULL && !cJSON_IsObject(tool_arguments)) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: Invalid arguments\r\n");
        send_mcp_reply_error(id, "Invalid arguments");
        return -1;
    }
    cJSON * stack_size = cJSON_GetObjectItem(params, "stackSize");
    if (stack_size != NULL && !cJSON_IsNumber(stack_size)) {
        LOG(LOG_LVL_ERROR, "[MCP] tools/call: Invalid stackSize\r\n");
        send_mcp_reply_error(id, "Invalid stackSize");
        return -1;
    }

    do_mcp_tool_call(id, tool_name->valuestring, tool_arguments, stack_size ? stack_size->valueint : DEFAULT_TOOLCALL_STACK_SIZE);
    return 0;
}

static int parse_json_mcp_payload(cJSON *json)
{
    // Check JSONRPC version
    cJSON * version = cJSON_GetObjectItem(json, "jsonrpc");
    if (version == NULL || !cJSON_IsString(version) || strcmp(version->valuestring, "2.0") != 0) {
        LOG(LOG_LVL_ERROR, "[MCP] Invalid JSONRPC version: %s\r\n", version ? version->valuestring : "null");
        return -1;
    }

    // Check method
    cJSON * method = cJSON_GetObjectItem(json, "method");
    if (method == NULL || !cJSON_IsString(method)) {
        LOG(LOG_LVL_ERROR, "[MCP] Missing method\r\n");
        return -1;
    }

    const char *method_str = method->valuestring;
    if (strstr(method_str, "notifications") == method_str) {
        return 0;
    }

    // Check params
    cJSON * params = cJSON_GetObjectItem(json, "params");
    if (params != NULL && !cJSON_IsObject(params)) {
        LOG(LOG_LVL_ERROR, "[MCP] Invalid params for method: %s\r\n", method_str);
        return -1;
    }

    cJSON * id = cJSON_GetObjectItem(json, "id");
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

int parse_json_mcp(cJSON *json)
{
    cJSON * payload = cJSON_GetObjectItem(json, "payload");
    if (cJSON_IsObject(payload)) {
       return parse_json_mcp_payload(payload);
    }
    return 0;
}

void mcp_tools_on_volume_changed(void (*cb)(int)) { _on_volume_changed = cb; }
