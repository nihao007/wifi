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

add_library(usr_app_xiaozhi_core
    app/usr_app_xiaozhi_core.c
)
target_include_directories(usr_app_xiaozhi_core PUBLIC
    ${LN_SDK_ROOT}/components
    app/protocols
    app/servers/xiaozhi
    app
    cfg
)
target_link_libraries(usr_app_xiaozhi_core
    PRIVATE
        uart_protocol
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

add_custom_command(TARGET usr_app_xiaozhi_core POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:usr_app_xiaozhi_core> ${LIB_OUTPUT_PATH}/
    COMMENT "Copying usr_app_xiaozhi_core library to ${LIB_OUTPUT_PATH}"
)

add_custom_command(TARGET websocket_client POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:websocket_client> ${LN_SDK_ROOT}/components/net/lwip-2.1.3/src/apps/websocket/
    COMMENT "Copying websocket_client library to ${LN_SDK_ROOT}/components/net/lwip-2.1.3/src/apps/websocket/"
)

# 添加一个自定义目标，用于显示拷贝完成信息
add_custom_target(copy_libs ALL
    DEPENDS uart_protocol usr_app_xiaozhi_core websocket_client
    COMMAND ${CMAKE_COMMAND} -E echo "All libraries have been copied to ${LIB_OUTPUT_PATH}"
)

else()

set(PROJ_ALL_SRC
    app/main.c
    app/usr_app.c
    app/protocols/uart_protocol.c
    app/usr_app_xiaozhi_core.c
    app/servers/xiaozhi/xiaozhi_server.c
    app/app_web_server.c
    app/app_ap_dns.c
    app/audio_ringbuffer.c
    app/audio_res_batlow.c
    app/audio_res_connected.c
    app/audio_res_netcfg.c
    app/audio_res_netcfgdone.c
    app/audio_res_netcfgfailed.c
    app/audio_res_wakeup.c
    bsp/serial_hw.c
    bsp/drv_adc_measure.c
    startup/startup_${CHIP_SERIAL}_gcc.c
    ${MODULE_SRC}
)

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
    app/servers
    app/protocols
)

include(gcc/gcc-custom-build-stage.cmake)

endif()
