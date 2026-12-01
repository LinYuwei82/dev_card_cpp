# DevCard 测试套件：独立 CMakeLists.txt，由根 CMakeLists.txt 最后 add_subdirectory 引入。
# 三个测试 target 都 link devcard_core 或 devcard_server，所以需要和这些库共享
# 同一个 DEVCARD_BUILD 编译期宏；devcard_add_build_stamp() 已在根 CMakeLists.txt
# include，这里直接调用即可（空值时自动 no-op）。

add_executable(devcard_core_tests test_core.cpp)
target_link_libraries(devcard_core_tests PRIVATE devcard_core)
devcard_add_build_stamp(devcard_core_tests)
# 检测层表驱动用例读发布端共用的判据向量（只读，不改文件内容——
# 该文件由 sync_guard.sh 三仓同步，任何改动都要过 test_shared_sync.py）。
target_compile_definitions(devcard_core_tests PRIVATE
    DEVCARD_VECTORS_FILE="${CMAKE_SOURCE_DIR}/tools/release/update_compare_vectors.json")
add_test(NAME devcard_core_tests COMMAND devcard_core_tests)

# UTF-8 边界模块：严格校验、宽窄往返、ACP 兜底、路径往返、系统错误文本。
add_executable(devcard_win_encoding_tests test_win_encoding.cpp)
target_link_libraries(devcard_win_encoding_tests PRIVATE win_encoding)
devcard_add_build_stamp(devcard_win_encoding_tests)
add_test(NAME devcard_win_encoding_tests COMMAND devcard_win_encoding_tests)

# 内嵌前端与 web/ 源文件的字节数/SHA256 一致性（抓 C2026 静默截断）；
# 顺带复核字体清单里的字节数与 SHA256（构建期从 web/fonts/ 生成）。
add_executable(devcard_web_assets_tests test_web_assets.cpp)
target_link_libraries(devcard_web_assets_tests PRIVATE devcard_server)
devcard_add_build_stamp(devcard_web_assets_tests)
target_compile_definitions(devcard_web_assets_tests PRIVATE
    DEVCARD_WEB_FONTS_DIR="${CMAKE_SOURCE_DIR}/web/fonts"
    DEVCARD_SERVER_SOURCE_DIR="${CMAKE_SOURCE_DIR}/server/src"
    DEVCARD_CORE_SOURCE_DIR="${CMAKE_SOURCE_DIR}/core/src")
add_test(NAME devcard_web_assets_tests COMMAND devcard_web_assets_tests)

# 新架构不得引用旧 Qt 线的 OPPOSans：查源码、可执行文件字符串、随包 fonts 目录。
add_test(NAME devcard_no_opposans_tests
    COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
        -DBINARY=$<TARGET_FILE:devcard-server>
        -DFONTS_DIR=${CMAKE_SOURCE_DIR}/web/fonts
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_no_opposans.cmake)

# native_io 异步 IPC 共享层：固定线程池、同文件串行、request_id 取消语义。
# 纯头文件实现，mac/Linux 上即可回归，不依赖 WebView。
find_package(Threads REQUIRED)
add_executable(devcard_native_io_ipc_tests
               "${CMAKE_CURRENT_SOURCE_DIR}/native_io_ipc_test.cpp")
target_include_directories(devcard_native_io_ipc_tests
                           PRIVATE "${CMAKE_SOURCE_DIR}/shell/common")
target_link_libraries(devcard_native_io_ipc_tests PRIVATE Threads::Threads)
if(WIN32)
  # timeBeginPeriod(1)：Windows 默认计时器精度约 15.6ms，会放大 5ms 睡眠，
  # 让“调用线程持续被调度”的断言失真；只影响测试进程，不改生产代码。
  target_link_libraries(devcard_native_io_ipc_tests PRIVATE winmm)
endif()
devcard_add_build_stamp(devcard_native_io_ipc_tests)
add_test(NAME devcard_native_io_ipc_tests COMMAND devcard_native_io_ipc_tests)

# 生成器本身的验收：跨字符切口、尺寸、换行保真、CR 政策、块数。
add_executable(devcard_embed_web_tests test_embed_web.cpp)
target_link_libraries(devcard_embed_web_tests PRIVATE devcard_core)
devcard_add_build_stamp(devcard_embed_web_tests)
target_compile_definitions(devcard_embed_web_tests PRIVATE
    DEVCARD_CMAKE_COMMAND="${CMAKE_COMMAND}"
    DEVCARD_EMBED_SCRIPT="${CMAKE_SOURCE_DIR}/cmake/embed_web.cmake")
add_test(NAME devcard_embed_web_tests COMMAND devcard_embed_web_tests)

# 接口契约测试（最小版）：认证闸门顺序、乐观锁 409 形状、
# 前端 app.js 的 /api/ 字面量与路由契约表比对。跨层改动靠它拦截，见文件头说明。
add_executable(devcard_api_contract_tests test_api_contract.cpp)
target_link_libraries(devcard_api_contract_tests PRIVATE devcard_server)
devcard_add_build_stamp(devcard_api_contract_tests)
target_compile_definitions(devcard_api_contract_tests PRIVATE
    DEVCARD_WEB_FONTS_DIR="${CMAKE_SOURCE_DIR}/web/fonts"
    DEVCARD_WEB_SOURCE_DIR="${CMAKE_SOURCE_DIR}/web")
add_test(NAME devcard_api_contract_tests COMMAND devcard_api_contract_tests)

# §10.7 性能基准与 M7 并发压测：手动入口，不注册 ctest（耗时且数字随机器变）。
# 退出码语义：0 达标 / 1 未达标 / 3 环境不具备。
add_executable(devcard_bench_core ${CMAKE_SOURCE_DIR}/tools/perf/bench_core.cpp)
target_link_libraries(devcard_bench_core PRIVATE devcard_core)

add_executable(devcard_bench_http ${CMAKE_SOURCE_DIR}/tools/perf/load_http.cpp)
target_link_libraries(devcard_bench_http PRIVATE devcard_server)
target_compile_definitions(devcard_bench_http PRIVATE
    DEVCARD_WEB_FONTS_DIR="${CMAKE_SOURCE_DIR}/web/fonts")
