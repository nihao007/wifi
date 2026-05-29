##################################  kernel  ####################################
set(KERNEL_SRC
    ${COMP_KERNEL_DIR}/FreeRTOS/Source/event_groups.c
    ${COMP_KERNEL_DIR}/FreeRTOS/Source/list.c
    ${COMP_KERNEL_DIR}/FreeRTOS/Source/queue.c
    ${COMP_KERNEL_DIR}/FreeRTOS/Source/tasks.c
    ${COMP_KERNEL_DIR}/FreeRTOS/Source/timers.c
    ${COMP_KERNEL_DIR}/FreeRTOS/hooks.c
    ${COMP_KERNEL_DIR}/FreeRTOS/Source/portable/GCC/ARM_CM4F/port.c
    ${COMP_KERNEL_DIR}/FreeRTOS/Source/portable/MemMang/heap_5.c
    ${COMP_KERNEL_DIR}/FreeRTOS_Adapter/freertos_common.c
    ${COMP_KERNEL_DIR}/FreeRTOS_Adapter/freertos_cpuusage.c
    ${COMP_KERNEL_DIR}/FreeRTOS_Adapter/freertos_debug.c
    ${COMP_KERNEL_DIR}/FreeRTOS_Adapter/freertos_mutex.c
    ${COMP_KERNEL_DIR}/FreeRTOS_Adapter/freertos_queue.c
    ${COMP_KERNEL_DIR}/FreeRTOS_Adapter/freertos_semaphore.c
    ${COMP_KERNEL_DIR}/FreeRTOS_Adapter/freertos_thread.c
    ${COMP_KERNEL_DIR}/FreeRTOS_Adapter/freertos_timer.c
)
include_directories(${COMP_KERNEL_DIR})
include_directories(${COMP_KERNEL_DIR}/osal)
include_directories(${COMP_KERNEL_DIR}/FreeRTOS_Adapter)
include_directories(${COMP_KERNEL_DIR}/FreeRTOS/Source/include)
include_directories(${COMP_KERNEL_DIR}/FreeRTOS/Source/portable/GCC/ARM_CM4F)
list(APPEND MODULE_SRC ${KERNEL_SRC})

##################################  LN_AT  #####################################
file(GLOB_RECURSE  LNAT_SRC  ${COMP_LNAT_DIR}/*.c)
include_directories(${COMP_LNAT_DIR})
include_directories(${COMP_LNAT_DIR}/adapter)
include_directories(${COMP_LNAT_DIR}/cmd)
include_directories(${COMP_LNAT_DIR}/parser)
include_directories(${COMP_LNAT_DIR}/transfer)
list(APPEND MODULE_SRC ${LNAT_SRC})

file(GLOB_RECURSE  LNAT_CMD_SRC  ${COMP_LNAT_CMD_DIR}/*.c)
file(GLOB_RECURSE  _NO_NEED_SRCS  ${COMP_LNAT_CMD_DIR}/ota/*.c)
list(REMOVE_ITEM LNAT_CMD_SRC ${_NO_NEED_SRCS})
file(GLOB_RECURSE  _NO_NEED_SRCS  ${COMP_LNAT_CMD_DIR}/bluetooth/*.c)
list(REMOVE_ITEM LNAT_CMD_SRC ${_NO_NEED_SRCS})
include_directories(${COMP_LNAT_CMD_DIR})
list(APPEND MODULE_SRC ${LNAT_CMD_SRC})

###################################  ping  #####################################
file(GLOB_RECURSE  PING_SRC  ${COMP_PING_DIR}/*.c)
include_directories(${COMP_PING_DIR})
list(APPEND MODULE_SRC ${PING_SRC})

###################################  iperf  ####################################
file(GLOB_RECURSE  IPERF_SRC  ${COMP_IPERF_DIR}/*.c)
include_directories(${COMP_IPERF_DIR})
list(APPEND MODULE_SRC ${IPERF_SRC})

###################################   kv   #####################################
file(GLOB_RECURSE  KV_SRC  ${COMP_KV_DIR}/*.c)
include_directories(${COMP_KV_DIR}/kv)
include_directories(${COMP_KV_DIR}/kv_port)
list(APPEND MODULE_SRC ${KV_SRC})

###################################  nvds  #####################################
file(GLOB_RECURSE  NVDS_SRC  ${COMP_NVDS_DIR}/*.c)
include_directories(${COMP_NVDS_DIR})
list(APPEND MODULE_SRC ${NVDS_SRC})

###################################  httpclient ################################
file(GLOB_RECURSE  HTTPCLIENT_SRC  ${COMP_HTTPSCLIENT_DIR}/src/*.c)
include_directories(${COMP_HTTPSCLIENT_DIR}/inc)
list(APPEND MODULE_SRC ${HTTPCLIENT_SRC})

###################################  mbedtls    ################################
file(GLOB_RECURSE  MBEDTLS_SRC  ${COMP_MBEDTLS_DIR}/library/*.c)
file(GLOB_RECURSE  MBEDTLS_WRAPPER_SRC  ${COMP_MBEDTLS_DIR}/port_ln/library/*.c)
include_directories(${COMP_MBEDTLS_DIR}/include)
include_directories(${COMP_MBEDTLS_DIR}/port_ln/include)
list(APPEND MODULE_SRC ${MBEDTLS_SRC})
list(APPEND MODULE_SRC ${MBEDTLS_WRAPPER_SRC})

###################################  websocket    ################################
file(GLOB_RECURSE  WEBSOCKET_SRC  ${LN_SDK_ROOT}/components/net/websocket_yocop/src/*.c)
include_directories(${LN_SDK_ROOT}/components/net/websocket_yocop/include)
list(APPEND MODULE_SRC ${WEBSOCKET_SRC})

###################################  aws    ####################################
set(AWS_SRC
    ${COMP_AWS_DIR}/aws_port/posix_compat/clock_freertos.c
    ${COMP_AWS_DIR}/aws_port/transport/network_transport.c
    ${COMP_AWS_DIR}/aws-iot-device-sdk-embedded-C/libraries/standard/coreMQTT/source/core_mqtt.c
    ${COMP_AWS_DIR}/aws-iot-device-sdk-embedded-C/libraries/standard/coreMQTT/source/core_mqtt_serializer.c
    ${COMP_AWS_DIR}/aws-iot-device-sdk-embedded-C/libraries/standard/coreMQTT/source/core_mqtt_state.c
    ${COMP_AWS_DIR}/aws-iot-device-sdk-embedded-C/libraries/standard/backoffAlgorithm/source/backoff_algorithm.c
)
include_directories(${COMP_AWS_DIR}/aws_port/transport)
include_directories(${COMP_AWS_DIR}/aws_port/posix_compat)
include_directories(${COMP_AWS_DIR}/aws_port/logging-stack)
include_directories(${COMP_AWS_DIR}/aws-iot-device-sdk-embedded-C/libraries/standard/coreMQTT/source/interface)
include_directories(${COMP_AWS_DIR}/aws-iot-device-sdk-embedded-C/libraries/standard/coreMQTT/source/include)
include_directories(${COMP_AWS_DIR}/aws-iot-device-sdk-embedded-C/libraries/standard/backoffAlgorithm/source/include)
list(APPEND MODULE_SRC ${AWS_SRC})

###################################  utils  ####################################
set(UTILS_SRC
    ${COMP_UTILS_DIR}/debug/CmBacktrace/cm_backtrace.c
    ${COMP_UTILS_DIR}/debug/ln_assert.c
    ${COMP_UTILS_DIR}/debug/log.c
    ${COMP_UTILS_DIR}/debug/ulog/ulog.c
    ${COMP_UTILS_DIR}/fifo/fifobuf.c
    ${COMP_UTILS_DIR}/reboot_trace/reboot_trace.c
    ${COMP_UTILS_DIR}/runtime/runtime.c
    ${COMP_UTILS_DIR}/setting/setting.c
    ${COMP_UTILS_DIR}/small_mem/small_mem/src/smem.c
    ${COMP_UTILS_DIR}/power_mgmt/ln_pm.c

    ${COMP_UTILS_DIR}/ln_psk_calc.c
    ${COMP_UTILS_DIR}/ln_sha1.c
    ${COMP_UTILS_DIR}/ln_aes.c
    ${COMP_UTILS_DIR}/ln_misc.c
    ${COMP_UTILS_DIR}/crc16.c
    ${COMP_UTILS_DIR}/crc32.c
    ${COMP_UTILS_DIR}/system_parameter.c
    ${COMP_UTILS_DIR}/wrap_stdio.c
    ${COMP_UTILS_DIR}/linux_compat/linux_compat_time.c
    ${COMP_UTILS_DIR}/fastpbkdf2/fastpbkdf2.c
    ${COMP_UTILS_DIR}/mempool/mempool.c
    ${COMP_UTILS_DIR}/ringbuffer/ringbuffer.c
    ${COMP_UTILS_DIR}/ringbuffer/ringbuffer_ext.c
    ${COMP_UTILS_DIR}/linearbuffer/src/linearbuffer.c
    ${COMP_UTILS_DIR}/rbuffer/rbuffer.c
    ${COMP_UTILS_DIR}/rbuffer/rqueue.c
)

include_directories(${COMP_UTILS_DIR})
include_directories(${COMP_UTILS_DIR}/runtime)
include_directories(${COMP_UTILS_DIR}/setting)
include_directories(${COMP_UTILS_DIR}/small_mem)
include_directories(${COMP_UTILS_DIR}/reboot_trace)
include_directories(${COMP_UTILS_DIR}/fifo)
include_directories(${COMP_UTILS_DIR}/debug)
include_directories(${COMP_UTILS_DIR}/debug/ulog)
include_directories(${COMP_UTILS_DIR}/debug/CmBacktrace)
include_directories(${COMP_UTILS_DIR}/linux_compat)
include_directories(${COMP_UTILS_DIR}/mempool)
include_directories(${COMP_UTILS_DIR}/ringbuffer)
include_directories(${COMP_UTILS_DIR}/linearbuffer)
include_directories(${COMP_UTILS_DIR}/rbuffer)
list(APPEND MODULE_SRC ${UTILS_SRC})

###################################  helix  ###################################

file(GLOB HELIX_SRC ${LN_SDK_ROOT}/components/codec/helix/*.c ${LN_SDK_ROOT}/components/codec/helix/real/*.c)
list(REMOVE_ITEM HELIX_SRC ${LN_SDK_ROOT}/components/codec/helix/real/polyphase.c)
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
    set(ASM_FILES "${LN_SDK_ROOT}/components/codec/helix/real/arm/asmmisc_gcc.s" "${LN_SDK_ROOT}/components/codec/helix//real/arm/asmpoly_thumb2_gcc.s")
else()
    message(FATAL_ERROR "Unsupported toolchain")
endif()
list(APPEND HELIX_SRC ${ASM_FILES})
include_directories("${LN_SDK_ROOT}/components/codec/helix/pub" "${LN_SDK_ROOT}/components/codec/helix/real")
list(APPEND MODULE_SRC ${HELIX_SRC})

###################################  serial  ###################################
file(GLOB_RECURSE  SERIAL_SRC  ${COMP_SERIAL_DIR}/*.c)
include_directories(${COMP_SERIAL_DIR})
list(APPEND MODULE_SRC ${SERIAL_SRC})

###################################   MCU   ####################################
set(MCU_SRC
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_adc.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_cache.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_common.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_dma.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_flash.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_qspi.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_uart.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_wdt.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_trng.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_gpio.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_spi.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_interrupt.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_clock.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_misc.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_ext.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_timer.c
    ${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal/hal_efuse.c
    ${MCU_LN882X_DIR}/${CHIP_SERIAL}/system_${CHIP_SERIAL}.c
)

include_directories(${MCU_LN882X_DIR}/${CHIP_SERIAL})
include_directories(${MCU_LN882X_DIR}/CMSIS_5.3.0)
include_directories(${MCU_LN882X_DIR}/driver_${CHIP_SERIAL})
include_directories(${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/hal)
include_directories(${MCU_LN882X_DIR}/driver_${CHIP_SERIAL}/reg)
list(APPEND MODULE_SRC ${MCU_SRC})

###############################   BLE (export) #################################
file(GLOB_RECURSE  BLE_LIB_IMPORT_SRC   ${COMP_BLE_DIR}/ble_lib_import/*.c)
file(GLOB_RECURSE  BLE_ARCH             ${COMP_BLE_DIR}/ble_arch/*.c)
file(GLOB_RECURSE  BLE_PROFILE_COMMON   ${COMP_BLE_DIR}/ble_profiles/prf_common/*.c)
file(GLOB_RECURSE  BLE_APP_COMP         ${COMP_BLE_DIR}/ble_app/*.c)
include_directories(${COMP_BLE_DIR})
include_directories(${COMP_BLE_DIR}/ble_arch)
include_directories(${COMP_BLE_DIR}/ble_profiles/prf_common)
include_directories(${COMP_BLE_DIR}/ble_lib_import)

include_directories(${COMP_BLE_DIR}/ble_app/ble_common)
include_directories(${COMP_BLE_DIR}/ble_app/ble_connection_manager)
include_directories(${COMP_BLE_DIR}/ble_app/ble_device_manager)
include_directories(${COMP_BLE_DIR}/ble_app/ble_event)
include_directories(${COMP_BLE_DIR}/ble_app/ble_gap/gap_advertising)
include_directories(${COMP_BLE_DIR}/ble_app/ble_gap/gap_misc)
include_directories(${COMP_BLE_DIR}/ble_app/ble_gap/gap_scan)
include_directories(${COMP_BLE_DIR}/ble_app/ble_gatt/gatt_client)
include_directories(${COMP_BLE_DIR}/ble_app/ble_gatt/gatt_common)
include_directories(${COMP_BLE_DIR}/ble_app/ble_gatt/gatt_server)
include_directories(${COMP_BLE_DIR}/ble_app/ble_import)
include_directories(${COMP_BLE_DIR}/ble_app/ble_smp)
include_directories(${COMP_BLE_DIR}/ble_app/ble_store)
include_directories(${COMP_BLE_DIR}/ble_app/ble_test)

include_directories(${COMP_BLE_DIR}/mac/ble/hl/api)
include_directories(${COMP_BLE_DIR}/mac/ble/hl/inc)
include_directories(${COMP_BLE_DIR}/mac/ble/ll/api)
include_directories(${COMP_BLE_DIR}/mac/ble/ll/import)
include_directories(${COMP_BLE_DIR}/mac/ble/ll/src)
include_directories(${COMP_BLE_DIR}/mac/ble/ll/src/llm)
include_directories(${COMP_BLE_DIR}/mac/em/api)
include_directories(${COMP_BLE_DIR}/mac/hci/api)
include_directories(${COMP_BLE_DIR}/mac/sch/api)
include_directories(${COMP_BLE_DIR}/mac/sch/import)
include_directories(${COMP_BLE_DIR}/modules/aes/api)
include_directories(${COMP_BLE_DIR}/modules/aes/api)
include_directories(${COMP_BLE_DIR}/modules/common/api)
include_directories(${COMP_BLE_DIR}/modules/dbg/api)
include_directories(${COMP_BLE_DIR}/modules/ecc_p256/api)
include_directories(${COMP_BLE_DIR}/modules/h4tl/api)
include_directories(${COMP_BLE_DIR}/modules/ke/api)
include_directories(${COMP_BLE_DIR}/modules/lib_ver/api)
include_directories(${COMP_BLE_DIR}/modules/nvds/api)
include_directories(${COMP_BLE_DIR}/modules/rf/api)
include_directories(${COMP_BLE_DIR}/modules/rwip/api)


list(APPEND MODULE_SRC ${BLE_LIB_IMPORT_SRC})
list(APPEND MODULE_SRC ${BLE_ARCH})
list(APPEND MODULE_SRC ${BLE_PROFILE_COMMON})
list(APPEND MODULE_SRC ${BLE_APP_COMP})

###################################   MISC  ####################################
set(MISC_SRC
    ${COMP_WIFI_DIR}/wifi_manager/wifi_manager.c
    ${COMP_WIFI_DIR}/wifi_lib_import/wifi_port.c
    ${COMP_LIBC_STUB_DIR}/newlib_stub.c
)
include_directories(${COMP_WIFI_DIR}/wifi_manager)
include_directories(${COMP_WIFI_DIR}/wifi_lib_import)
include_directories(${COMP_WIFI_DIR}/wifi_lib_export)
list(APPEND MODULE_SRC ${MISC_SRC})

###################################  cJSON  ####################################
set(CJSON_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/cJSON-1.7.18/cJSON.c
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/cJSON-1.7.18/cJSON_Utils.c
)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/modules/cJSON-1.7.18)
list(APPEND MODULE_SRC ${CJSON_SRC})

############################### button ####################################
set(MULTIBUTTON_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/button/button.c
)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/modules/button)
list(APPEND MODULE_SRC ${MULTIBUTTON_SRC})

############################### Fornax Boot ####################################
set(FORTAX_BOOT_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/gx_fornax_boot/common/crc.c
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/gx_fornax_boot/porting/porting_uart.c
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/gx_fornax_boot/porting/porting_common.c
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/gx_fornax_boot/bootfile/fornax_nre.boot.c
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/gx_fornax_boot/protocol.c
)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/modules/gx_fornax_boot/include)
list(APPEND MODULE_SRC ${FORTAX_BOOT_SRC})

###################################  FOTA  #####################################
set(FOTA_SRC
    ${COMP_FOTA_DIR}/ota_agent/ota_port.c
    ${COMP_FOTA_DIR}/ota_agent/ota_image.c
)
include_directories(${COMP_FOTA_DIR}/ota_agent)
include_directories(${COMP_PARTMGR_DIR})
list(APPEND MODULE_SRC ${FOTA_SRC})

###################################  MQTT  #####################################
set(MQTT_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/mqtt_client/mqtt_client.c
)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/mqtt_client)
list(APPEND MODULE_SRC ${MQTT_SRC})

set_source_files_properties(
    ${MODULE_SRC}
    PROPERTIES COMPILE_FLAGS "-w"
)