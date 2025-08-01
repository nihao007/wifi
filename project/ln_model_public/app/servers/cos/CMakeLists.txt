set(server_static_target "server")

file(GLOB_RECURSE SERVER_SRC *.c)
add_library(${server_static_target} STATIC ${SERVER_SRC})

target_link_libraries(${server_static_target} PUBLIC
    coapi_lite_rel
    lwip
    -lm
)

target_link_directories(${server_static_target} PUBLIC
    api/lib
)

target_compile_options(${server_static_target} PRIVATE
    -Wno-format-nonliteral
)

target_include_directories(${server_static_target} PRIVATE
    # ${LN_SDK_ROOT}/project/${USER_PROJECT}/bsp
    api/inc/co
    api/inc/coapi
    app
    core/inc/adapter
    core/inc/dps
    core/inc/main
    core/inc/service
    core/inc/skills
    core/inc/speech
    ${LN_SDK_ROOT}/project/${USER_PROJECT}
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/cfg
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app/audio #TODO
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app/network #TODO
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app/ota #TODO
    ${LN_SDK_ROOT}/project/${USER_PROJECT}/app/servers
)
