# 在文件开头添加选项
option(BUILD_LIBS "Build libraries" OFF)

# 定义库文件的目标路径
set(LIB_OUTPUT_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lib)

include(ProjModuleCollect.cmake)

if (BUILD_LIBS)
# 添加API库
add_library(uart_protocol
    app/protocols/uart_protocol.c
)
target_include_directories(uart_protocol PUBLIC
    ${LN_SDK_ROOT}/components
    app/protocols
    cfg
    bsp
)

add_library(websocket_client
    ${LN_SDK_ROOT}/components/net/lwip-2.1.3/src/apps/websocket/websocket_client.c
)
target_include_directories(websocket_client PUBLIC
    ${LN_SDK_ROOT}/components
    ${LN_SDK_ROOT}/components/net/lwip-2.1.3/src/port/ln_osal/include
    ${LN_SDK_ROOT}/components/net/lwip-2.1.3/src/include
    cfg
)
target_link_libraries(websocket_client
    PRIVATE
        lwip
)

# 确保输出目录存在
file(MAKE_DIRECTORY ${LIB_OUTPUT_PATH})

# 为每个库添加后置构建命令来拷贝文件
add_custom_command(TARGET uart_protocol POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:uart_protocol> ${LIB_OUTPUT_PATH}/
    COMMENT "Copying uart_protocol library to ${LIB_OUTPUT_PATH}"
)

add_custom_command(TARGET websocket_client POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:websocket_client> ${LN_SDK_ROOT}/components/net/lwip-2.1.3/src/apps/websocket/
    COMMENT "Copying websocket_client library to ${LN_SDK_ROOT}/components/net/lwip-2.1.3/src/apps/websocket/"
)

# 添加一个自定义目标，用于显示拷贝完成信息
add_custom_target(copy_libs ALL
    DEPENDS uart_protocol websocket_client
    COMMAND ${CMAKE_COMMAND} -E echo "All libraries have been copied to ${LIB_OUTPUT_PATH}"
)

else()

set(PROJ_ALL_SRC
    app/main.c
    app/usr_app.c
    app/usr_ble_app.c
    app/board_info.c
    app/smartbot/smartbot.c
    app/smartbot/smartbot_modes.c
    app/smartbot/smartbot_player.c
    app/smartbot/smartbot_protocol.c
    app/servers/xiaozhi/cli_license.c
    app/servers/xiaozhi/hmac_mgmt.c
    app/servers/xiaozhi/ota_activate.c
    app/servers/xiaozhi/xiaozhi_server.c
    app/servers/xiaozhi/mcp.c
    app/network/network_manager.c
    app/ota/ota_upgrade.c
    app/ota/ota_gx8006.c
    app/ui/ui_button.c
    app/audio/audio_buffer.c
    bsp/serial_hw.c
    bsp/serial_async_tim.c
    bsp/drv_adc_measure.c
    startup/startup_${CHIP_SERIAL}_gcc.c
    ${MODULE_SRC}
)

file(GLOB_RECURSE  AUDIO_RES_SRC  app/audio/audio_res*.c)
list(APPEND PROJ_ALL_SRC ${AUDIO_RES_SRC})

set(COMP_DHCPD_SUPPORT          ON  PARENT_SCOPE)
set(COMP_LWIP_SUPPORT           ON  PARENT_SCOPE)

#----------------------------   project output elf   ---------------------------
set(TARGET_ELF_NAME                         ${USER_PROJECT})
set(pro_executable_target                   ${TARGET_ELF_NAME}.elf)
add_executable(${pro_executable_target}     ${PROJ_ALL_SRC})

target_link_libraries(${pro_executable_target}
    PUBLIC
    ln::dhcpd
    lwip
    ${CHIP_SERIAL}_wifi
    ${CHIP_SERIAL}_ble_full_stack
    -lc -lm -lnosys

    PRIVATE
    -T${LINKER_SCRIPT}
    ${EXTRA_LINK_FLAGS}
)

target_link_directories(${pro_executable_target}
    PRIVATE
    ${LN_SDK_ROOT}/lib/gcclib
)

target_include_directories(${pro_executable_target}
    PRIVATE
    app
    bsp
    cfg
    modules
    app/smartbot
    app/network
    app/ota
    app/audio
    app/servers
    app/ui
)

include(gcc/gcc-custom-build-stage.cmake)

endif()
