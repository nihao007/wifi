include(ProjModuleCollect.cmake)

set (USE_BLUFI_CONFIG OFF)

if (USE_BLUFI_CONFIG)
set (NET_CFG_SRC
    app/blufi_netmgr.c
    app/blufi_port.c
    app/blufi.c)
else()
set (NET_CFG_SRC
    app/usr_ble_app.c
    app/network/network_manager.c)
endif()

set(PROJ_ALL_SRC
    app/main.c
    app/usr_app.c
    ${NET_CFG_SRC}
    app/board_info.c
    app/audio/audio_stream.c
    app/audio/audio_pipeline.c
    app/audio/audio_processor_mp3_dec.c
    app/audio/audio_processor_pcm_mixer.c
    app/audio/audio_processor_pcm_resample.c
    app/audio/audio_processor_opus_bypass.c
    app/servers/server_comm.c
    app/smartbot/smartbot.c
    app/smartbot/smartbot_modes.c
    app/smartbot/smartbot_player.c
    app/smartbot/smartbot_protocol.c
    app/network/network_monitor.c
    app/ota/ota_upgrade.c
    app/ota/ota_gx8006.c
    app/ui/ui_button.c
    bsp/serial_hw.c
    bsp/serial_async_tim.c
    bsp/drv_adc_measure.c
    startup/startup_${CHIP_SERIAL}_gcc.c
    ${MODULE_SRC}
)

# 选择服务器实现
# set(SERVER_IMPL qiniu)
set(SERVER_IMPL xiaozhi)

# 根据服务器实现自动选择音频资源版本
if(SERVER_IMPL STREQUAL "qiniu")
    set(CONFIG_USE_AUDIO_RES_V2 ON)
    list(APPEND PROJ_ALL_SRC app/smartbot/smartbot_audio_res_v2.c)
    message(STATUS "Server: ${SERVER_IMPL} - Using smartbot_audio_res_v2.c")
elseif(SERVER_IMPL STREQUAL "xiaozhi")
    set(CONFIG_USE_AUDIO_RES_V2 OFF)
    list(APPEND PROJ_ALL_SRC app/smartbot/smartbot_audio_res.c)
    message(STATUS "Server: ${SERVER_IMPL} - Using smartbot_audio_res.c")
else()
    message(FATAL_ERROR "Unknown SERVER_IMPL: ${SERVER_IMPL}")
endif()


set(COMP_DHCPD_SUPPORT          ON  PARENT_SCOPE)
set(COMP_LWIP_SUPPORT           ON  PARENT_SCOPE)

#----------------------------   project output elf   ---------------------------
set(TARGET_ELF_NAME                         ${USER_PROJECT})
set(pro_executable_target                   ${TARGET_ELF_NAME}.elf)
add_executable(${pro_executable_target}     ${PROJ_ALL_SRC})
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
