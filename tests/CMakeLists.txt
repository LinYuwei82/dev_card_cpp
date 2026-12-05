# DevCard 测试套件：独立 CMakeLists.txt，由根 CMakeLists.txt 最后 add_subdirectory 引入。
# 三个测试 target 都 link devcard_core 或 devcard_server，所以需要和这些库共享
# 同一个 DEVCARD_BUILD 编译期宏；devcard_add_build_stamp() 已在根 CMakeLists.txt
# include，这里直接调用即可（空值时自动 no-op）。

add_executable(devcard_core_tests
    test_main.cpp
    device_tests.cpp
    device_import_tests.cpp
    user_auth_tests.cpp
    path_encoding_tests.cpp
    backup_tests.cpp
    settings_print_tests.cpp)
target_link_libraries(devcard_core_tests PRIVATE devcard_core)
target_include_directories(devcard_core_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
devcard_add_build_stamp(devcard_core_tests)
add_test(NAME devcard_core_tests COMMAND devcard_core_tests)

# 2.x 身份隔离：旧环境变量、旧库/旧备份拒绝、桌面动态端口。
add_executable(devcard_identity_tests identity_test.cpp)
target_link_libraries(devcard_identity_tests PRIVATE devcard_server)
devcard_add_build_stamp(devcard_identity_tests)
target_compile_definitions(devcard_identity_tests PRIVATE
    DEVCARD_WEB_FONTS_DIR="${CMAKE_SOURCE_DIR}/frontend/public/fonts")
add_test(NAME devcard_identity_tests COMMAND devcard_identity_tests)

if(DEVCARD_BUILD_SHELL AND TARGET devcard-desktop)
  add_executable(devcard_desktop_options_tests desktop_options_test.cpp
                 "${CMAKE_SOURCE_DIR}/shell/fenestra/desktop_options.cpp")
  target_link_libraries(devcard_desktop_options_tests PRIVATE devcard_server)
  target_include_directories(devcard_desktop_options_tests PRIVATE
                             "${CMAKE_SOURCE_DIR}/shell/fenestra")
  devcard_add_build_stamp(devcard_desktop_options_tests)
  add_test(NAME devcard_desktop_options_tests COMMAND devcard_desktop_options_tests)

  add_executable(devcard_base64_codec_tests base64_codec_test.cpp
                 "${CMAKE_SOURCE_DIR}/shell/fenestra/json_codec.cpp")
  target_compile_features(devcard_base64_codec_tests PRIVATE cxx_std_23)
  target_link_libraries(devcard_base64_codec_tests PRIVATE devcard_server fns_kernel)
  target_include_directories(devcard_base64_codec_tests PRIVATE
                             "${CMAKE_SOURCE_DIR}/shell/fenestra")
  add_test(NAME devcard_base64_codec_tests COMMAND devcard_base64_codec_tests)
endif()

# UTF-8 边界模块：严格校验、宽窄往返、ACP 兜底、路径往返、系统错误文本。
add_executable(devcard_win_encoding_tests test_win_encoding.cpp)
target_link_libraries(devcard_win_encoding_tests PRIVATE win_encoding)
devcard_add_build_stamp(devcard_win_encoding_tests)
add_test(NAME devcard_win_encoding_tests COMMAND devcard_win_encoding_tests)

# 新架构不得引用旧 Qt 线的 OPPOSans：查源码、可执行文件字符串、随包 fonts 目录。
add_test(NAME devcard_no_opposans_tests
    COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
        -DBINARY=$<TARGET_FILE:devcard-server>
        -DFONTS_DIR=${CMAKE_SOURCE_DIR}/frontend/public/fonts
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_no_opposans.cmake)

# Vite dist 通用 manifest：字节、SHA256、MIME、路径安全与缓存。
add_executable(devcard_frontend_assets_tests frontend_assets_test.cpp)
target_link_libraries(devcard_frontend_assets_tests PRIVATE devcard_server)
target_compile_definitions(devcard_frontend_assets_tests PRIVATE
    DEVCARD_WEB_FONTS_DIR="${CMAKE_SOURCE_DIR}/frontend/public/fonts")
devcard_add_build_stamp(devcard_frontend_assets_tests)
add_test(NAME devcard_frontend_assets_tests COMMAND devcard_frontend_assets_tests)

add_executable(devcard_frontend_http_tests frontend_http_test.cpp)
target_link_libraries(devcard_frontend_http_tests PRIVATE devcard_server)
target_include_directories(devcard_frontend_http_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
devcard_add_build_stamp(devcard_frontend_http_tests)
target_compile_definitions(devcard_frontend_http_tests PRIVATE
    DEVCARD_WEB_FONTS_DIR="${CMAKE_SOURCE_DIR}/frontend/public/fonts")
add_test(NAME devcard_frontend_http_tests COMMAND devcard_frontend_http_tests)

add_test(NAME devcard_embed_frontend_python
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/verify/test_embed_frontend.py")
add_test(NAME devcard_code_size
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/verify/check_code_size.py")

# 接口契约测试（最小版）：认证闸门顺序、乐观锁 409 形状、
# 前端 app.js 的 /api/ 字面量与路由契约表比对。跨层改动靠它拦截，见文件头说明。
add_executable(devcard_api_contract_tests test_api_contract.cpp)
target_link_libraries(devcard_api_contract_tests PRIVATE devcard_server)
devcard_add_build_stamp(devcard_api_contract_tests)
target_compile_definitions(devcard_api_contract_tests PRIVATE
    DEVCARD_WEB_FONTS_DIR="${CMAKE_SOURCE_DIR}/frontend/public/fonts"
    DEVCARD_WEB_SOURCE_DIR="${CMAKE_SOURCE_DIR}/frontend/src")
add_test(NAME devcard_api_contract_tests COMMAND devcard_api_contract_tests)

# §10.7 性能基准与 M7 并发压测：手动入口，不注册 ctest（耗时且数字随机器变）。
# 退出码语义：0 达标 / 1 未达标 / 3 环境不具备。
add_executable(devcard_bench_core ${CMAKE_SOURCE_DIR}/tools/perf/bench_core.cpp)
target_link_libraries(devcard_bench_core PRIVATE devcard_core)

add_executable(devcard_bench_http ${CMAKE_SOURCE_DIR}/tools/perf/load_http.cpp)
target_link_libraries(devcard_bench_http PRIVATE devcard_server)
target_compile_definitions(devcard_bench_http PRIVATE
    DEVCARD_WEB_FONTS_DIR="${CMAKE_SOURCE_DIR}/frontend/public/fonts")
