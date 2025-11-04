#include "cJSON.h"
#include "core/mcp_core.h"
#include "mcp_tools.h"
#include "mcp_server.h"
#include "utils/debug/log.h"

void mcp_server_set_volume_callback(void (*cb)(int))
{
    mcp_tools_set_volume_callback(cb);
}

void mcp_server_set_play_local_callback(int (*cb)(int))
{
    mcp_tools_set_play_local_callback(cb);
}

void mcp_server_set_abort_speaking(int (*cb)(char *, const char *))
{
    mcp_tools_set_abort_speaking(cb);
}

void mcp_server_wakeup_notification(int event_id)
{
    mcp_tools_wakeup_notification(event_id);
}

const unsigned char *mcp_server_get_local_audio_data(void)
{
    return mcp_tool_get_local_audio_data();
}

int mcp_server_parse_json(cJSON *json)
{
    return mcp_core_parse_json(json);
}

int mcp_server_init(void)
{
    if (mcp_tools_init() != 0) {
        LOG(LOG_LVL_ERROR, "Failed to mcp tools\n");
        return -1;
    }

    return 0;
}
