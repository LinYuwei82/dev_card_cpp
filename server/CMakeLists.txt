set(WEB_ASSETS_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/web_assets.cpp")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")

set(FRONTEND_DIR "${CMAKE_SOURCE_DIR}/frontend")
set(FRONTEND_DIST "${FRONTEND_DIR}/dist")
set(WEB_DIR "${FRONTEND_DIST}")
find_program(DEVCARD_NPM npm REQUIRED)
set(FRONTEND_DEPS_STAMP "${CMAKE_CURRENT_BINARY_DIR}/frontend-deps.stamp")
add_custom_command(
    OUTPUT "${FRONTEND_DEPS_STAMP}"
    COMMAND "${DEVCARD_NPM}" ci --no-audit --no-fund
    COMMAND "${CMAKE_COMMAND}" -E touch "${FRONTEND_DEPS_STAMP}"
    WORKING_DIRECTORY "${FRONTEND_DIR}"
    DEPENDS "${FRONTEND_DIR}/package-lock.json" "${FRONTEND_DIR}/package.json"
    COMMENT "Installing locked frontend dependencies"
    VERBATIM
)
add_custom_target(devcard_frontend_build
    COMMAND "${DEVCARD_NPM}" run build
    WORKING_DIRECTORY "${FRONTEND_DIR}"
    BYPRODUCTS "${FRONTEND_DIST}/index.html"
    DEPENDS "${FRONTEND_DEPS_STAMP}"
    COMMENT "Building Svelte frontend"
    VERBATIM
)
# Vite 的 hash 资源列表每次可能变化；该 phony 文件使嵌入器在每次构建后运行，
# 不能只依赖 index.html 的时间戳，否则新 JS chunk 可能不会进入二进制。
set(FRONTEND_ALWAYS_STAMP "${CMAKE_CURRENT_BINARY_DIR}/frontend.always")
add_custom_command(
    OUTPUT "${FRONTEND_ALWAYS_STAMP}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${FRONTEND_ALWAYS_STAMP}"
    DEPENDS devcard_frontend_build
    COMMENT "Checking complete frontend asset manifest"
    VERBATIM
)
add_custom_command(
    OUTPUT "${WEB_ASSETS_CPP}"
    COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_SOURCE_DIR}/tools/verify/embed_frontend.py"
            --input "${FRONTEND_DIST}"
            --output "${WEB_ASSETS_CPP}"
    DEPENDS "${FRONTEND_ALWAYS_STAMP}"
            "${CMAKE_SOURCE_DIR}/tools/verify/embed_frontend.py"
    VERBATIM
)

set(FONT_SOURCE_DIR "${CMAKE_SOURCE_DIR}/frontend/public/fonts")
set(FONT_MANIFEST_H "${CMAKE_CURRENT_BINARY_DIR}/generated/font_manifest.h")
add_custom_command(
    OUTPUT "${FONT_MANIFEST_H}"
    COMMAND ${CMAKE_COMMAND}
            -DFONT_DIR=${FONT_SOURCE_DIR}
            -DOUTPUT=${FONT_MANIFEST_H}
            -P ${CMAKE_SOURCE_DIR}/cmake/font_manifest.cmake
    DEPENDS "${FONT_SOURCE_DIR}/NotoSansSC-Regular.subset.ttf"
            "${FONT_SOURCE_DIR}/NotoSansSC-Bold.subset.ttf"
            "${CMAKE_SOURCE_DIR}/cmake/font_manifest.cmake"
    VERBATIM
)

add_library(devcard_server STATIC
    src/server.cpp
    src/error_status.cpp
    src/guards.cpp
    src/http_json.cpp
    src/logo_store.cpp
    src/rate_limit.cpp
    src/sessions.cpp
    src/routes_assets.cpp
    src/routes_devices.cpp
    src/routes_print.cpp
    src/routes_session.cpp
    src/routes_system.cpp
    src/routes_users.cpp
    src/security_handlers.cpp
    src/platform_paths.cpp
    src/runtime_env.cpp
    src/distribution.cpp
    src/config.cpp
    src/instance_lock.cpp
    src/heartbeat.cpp
    src/font_coverage.cpp
    src/web_assets_check.cpp
    src/web_assets.cpp
    src/mime_types.cpp
    "${WEB_ASSETS_CPP}"
    "${FONT_MANIFEST_H}"
)
target_include_directories(devcard_server PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
    "${CMAKE_SOURCE_DIR}/third_party/httplib"
)
target_compile_definitions(devcard_server PRIVATE
    DEVCARD_VERSION="${DEVCARD_VERSION_STRING}"
    # accept 队列深度。httplib 默认 5（third_party/httplib/httplib.h:141），
    # 20 并发建连会被拒；只从构建侧抬高，不改内嵌依赖本体。
    CPPHTTPLIB_LISTEN_BACKLOG=128
)
target_link_libraries(devcard_server PUBLIC devcard_core)
if(WIN32)
    # ws2_32: sockets（httplib / inet_ntop）；iphlpapi: 枚举本机私有 IPv4；
    # version: 读 PE 版本资源；shell32: CommandLineToArgvW（重启时沿用原参数）。
    target_link_libraries(devcard_server PUBLIC ws2_32 iphlpapi version shell32)
endif()

# 可选构建号注入（两个 target 都要打：devcard_server 是库、devcard-server 是可执行）。
devcard_add_build_stamp(devcard_server)

add_executable(devcard-server src/main.cpp)
devcard_add_version_rc(devcard-server)
devcard_add_build_stamp(devcard-server)
target_compile_definitions(devcard-server PRIVATE
    DEVCARD_VERSION="${DEVCARD_VERSION_STRING}"
)
target_link_libraries(devcard-server PRIVATE devcard_server)

# 字体必须跟着每个可执行文件走：只管 DevCard 的话，server 单独分发到别的目录时
# /fonts/ 会 404，导出在运行期才中止。两份字体是导出前门禁，缺一颗都不行。
set(DEVCARD_SERVER_FONTS
    "${PROJECT_SOURCE_DIR}/frontend/public/fonts/NotoSansSC-Regular.subset.ttf"
    "${PROJECT_SOURCE_DIR}/frontend/public/fonts/NotoSansSC-Bold.subset.ttf")
add_custom_command(TARGET devcard-server POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:devcard-server>/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${DEVCARD_SERVER_FONTS}
        "$<TARGET_FILE_DIR:devcard-server>/fonts"
    COMMENT "复制子集字体到 devcard-server 输出目录 fonts/"
)
