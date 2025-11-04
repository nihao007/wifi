set(server_static_target "server")

file(GLOB SERVER_SRC *.c
                     mcp_server/core/mcp_core.c
                     mcp_server/mcp_server.c)

# 选择MCP实现
set(MCP_TOOL smart_toilet)

message(STATUS "MCP_TOOL: ${MCP_TOOL}")
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/mcp_server/mcp_tools/${MCP_TOOL})

set(ALL_SRCS ${SERVER_SRC} ${MCP_SERVER_SRC})

add_library(${server_static_target} STATIC ${ALL_SRCS})

target_link_libraries(${server_static_target} PRIVATE
    lwip
)

target_include_directories(${server_static_target} PRIVATE
    # ${LN_SDK_ROOT}/project/${USER_PROJECT}/bsp
    ${LN_SDK_ROOT}/project/${USER_PROJECT}
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/cfg
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app/audio #TODO
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app/network #TODO
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app/ota #TODO
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app/servers
    ${CMAKE_CURRENT_LIST_DIR}/mcp_server
    ${CMAKE_CURRENT_LIST_DIR}/mcp_server/core
    ${CMAKE_CURRENT_LIST_DIR}/mcp_server/mcp_tools
    ${CMAKE_CURRENT_LIST_DIR}/mcp_server/mcp_tools/${MCP_TOOL}
)
