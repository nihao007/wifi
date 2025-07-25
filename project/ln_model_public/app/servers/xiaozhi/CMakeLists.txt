set(server_static_target "server")

file(GLOB SERVER_SRC *.c)
add_library(${server_static_target} STATIC ${SERVER_SRC})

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
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app/smartbot #TODO
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app/servers
)
