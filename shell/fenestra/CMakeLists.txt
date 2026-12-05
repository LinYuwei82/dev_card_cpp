cmake_minimum_required(VERSION 3.28)

# Fenestra is pinned in cmake/FenestraVersion.cmake. Local checkout is only
# an explicit development override, never an implicit floating dependency.
include("${CMAKE_SOURCE_DIR}/cmake/FenestraVersion.cmake")
set(FENESTRA_ENABLE_UPDATER ON CACHE BOOL "Use the single Fenestra update engine" FORCE)
set(FENESTRA_BUILD_TESTS OFF CACHE BOOL "Do not build framework tests in DevCard" FORCE)

# 固定的 Fenestra 0.2.1-beta.143 在 fns/kernel/command.h 使用 std::stop_token
# 但未包含 <stop_token>，Xcode 16 / MSVC 2022 / GCC 13 都不再间接提供。
# 上游 afb1d0e 已修复；升级 DEVCARD_FENESTRA_COMMIT 后删除本段。
if(MSVC)
  add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/FIstop_token>")
elseif(UNIX)
  add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-include;stop_token>")
endif()

if(DEVCARD_FENESTRA_SOURCE_DIR)
  add_subdirectory("${DEVCARD_FENESTRA_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/fenestra" EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(fenestra
    URL "${DEVCARD_FENESTRA_ARCHIVE_URL}"
    URL_HASH "SHA256=${DEVCARD_FENESTRA_ARCHIVE_SHA256}"
  )
  FetchContent_MakeAvailable(fenestra)
endif()

if(NOT TARGET fns_kernel)
  message(FATAL_ERROR "固定的 Fenestra 版本未提供 fns_kernel target")
endif()

add_executable(devcard-desktop
  main.cpp
  app_bootstrap.cpp
  app_bootstrap.h
  commands_app.cpp
  commands_app.h
  desktop_options.cpp
  desktop_options.h
  file_transfer.cpp
  file_transfer.h
  json_codec.cpp
  json_codec.h
  print_service.cpp
  print_service.h
  commands_shell.cpp
  commands_shell.h
  commands_update.cpp
  commands_update.h
  update_service.cpp
  update_service.h
  shell_paths.cpp
  shell_paths.h
)
target_compile_features(devcard-desktop PRIVATE cxx_std_23)
target_compile_definitions(devcard-desktop PRIVATE
  DEVCARD_VERSION="${DEVCARD_VERSION_STRING}"
)
target_link_libraries(devcard-desktop PRIVATE devcard_server fns_kernel fns_platform fns_updater)
target_include_directories(devcard-desktop PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
devcard_add_build_stamp(devcard-desktop)
set_target_properties(devcard-desktop PROPERTIES OUTPUT_NAME "DevCard2")

set(DEVCARD_DESKTOP_FONT_FILES
    "${CMAKE_SOURCE_DIR}/frontend/public/fonts/NotoSansSC-Regular.subset.ttf"
    "${CMAKE_SOURCE_DIR}/frontend/public/fonts/NotoSansSC-Bold.subset.ttf")
if(APPLE)
  set(DEVCARD_DESKTOP_RESOURCES "$<TARGET_FILE_DIR:devcard-desktop>/../Resources")
  add_custom_command(TARGET devcard-desktop POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${DEVCARD_DESKTOP_RESOURCES}/fonts"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            ${DEVCARD_DESKTOP_FONT_FILES} "${DEVCARD_DESKTOP_RESOURCES}/fonts"
    COMMENT "Copying required print fonts into DevCard2.app"
    VERBATIM)
  set_target_properties(devcard-desktop PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_NAME "DevCard 2"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.yuwei.devcard2"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/mac/Info.plist.in"
  )
endif()
