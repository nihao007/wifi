#ifndef _MCP_H_
#define _MCP_H_

#include "cJSON.h"
#include <stdbool.h>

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

typedef cJSON * (*mcp_tool_call_t)(mcp_property_t *args, int args_count);

// implemented in xiaozhi_server.c
int send_json_mcp_message_alloc(const char * payload, int max_alloc_size);

int parse_json_mcp(cJSON *json);

void mcp_tools_on_volume_changed(void (*cb)(int));

#endif
