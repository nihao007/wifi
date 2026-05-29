include(ProjModuleCollect.cmake)

# 选择服务器实现
set(SERVER_IMPL iwo)

set(PROJ_ALL_SRC
    app/main.c
    app/application.c
    app/asset/asset.c
    app/asset/exflash_programmer.c
    app/board.c
    app/input.c
    app/display/display.c
    app/smartbot/src/smartbot.c
    app/smartbot/src/smartbot_modes.c
    app/smartbot/src/smartbot_player.c
    app/smartbot/src/smartbot_protocol.c
    app/network/blufi.c
    app/network/network_manager.c
    app/network/network_monitor.c
    app/ota/ota_upgrade.c
    bsp/serial_hw.c
    bsp/serial_async_tim.c
    startup/startup_${CHIP_SERIAL}_gcc.c
    ${MODULE_SRC}
)

# 根据服务器实现自动选择音频资源版本
if(SERVER_IMPL STREQUAL "qiniu")
    set(CONFIG_USE_AUDIO_RES_V2 ON)
    list(APPEND PROJ_ALL_SRC app/smartbot/src/smartbot_audio_res_v2.c)
    message(STATUS "Server: ${SERVER_IMPL} - Using smartbot_audio_res_v2.c")
else()
    set(CONFIG_USE_AUDIO_RES_V2 OFF)
    list(APPEND PROJ_ALL_SRC app/smartbot/src/smartbot_audio_res.c)
    message(STATUS "Server: ${SERVER_IMPL} - Using smartbot_audio_res.c")
endif()


set(COMP_DHCPD_SUPPORT ON PARENT_SCOPE)
set(COMP_LWIP_SUPPORT ON PARENT_SCOPE)

#----------------------------   project output elf   ---------------------------
set(TARGET_ELF_NAME ${USER_PROJECT})
set(pro_executable_target ${TARGET_ELF_NAME}.elf)
add_executable(${pro_executable_target} ${PROJ_ALL_SRC})
if(CONFIG_USE_AUDIO_RES_V2)
    target_compile_definitions(${pro_executable_target} PRIVATE CONFIG_USE_AUDIO_RES_V2)
endif()

message(STATUS "SERVER_IMPL: ${SERVER_IMPL}")
string(TOUPPER ${SERVER_IMPL} SERVER_IMPL_UPPER)
set(SERVER_IMPL_MACRO "CONFIG_SERVER_IMPL_${SERVER_IMPL_UPPER}")
target_compile_definitions(${pro_executable_target} PRIVATE ${SERVER_IMPL_MACRO})
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/app/servers/${SERVER_IMPL})

target_link_libraries(${pro_executable_target}
    PUBLIC
    ln::dhcpd
    lwip
    server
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
    app/asset
    bsp
    cfg
    modules
    app/display/
    app/smartbot/inc
    app/network
    app/ota
    app/servers
)

include(gcc/gcc-custom-build-stage.cmake)
