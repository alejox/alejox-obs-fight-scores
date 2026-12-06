cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)

if(NOT ENABLE_FRONTEND_API OR NOT ENABLE_QT)
  message(FATAL_ERROR "obs-fight-scores requires ENABLE_FRONTEND_API and ENABLE_QT.")
endif()

include(compilerconfig)
include(defaults)
include(helpers)

add_subdirectory(src)

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
find_package(obs-frontend-api REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

target_link_libraries(
  ${CMAKE_PROJECT_NAME}
  PRIVATE fight-core fight-feed fight-update OBS::libobs OBS::obs-frontend-api Qt6::Core Qt6::Gui Qt6::Widgets
)
target_compile_options(
  ${CMAKE_PROJECT_NAME}
  PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
)

set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE src)
target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/plugin_main.cpp
    src/obs/match_picker.cpp
    src/obs/panel_source.cpp
    src/obs/replay_dock.cpp
    src/obs/scoreboard_source.cpp
    src/obs/services.cpp
    src/render/design_painter.cpp
    src/render/panel_builder.cpp
    src/render/panel_painter.cpp
    src/render/scoreboard_painter.cpp
    src/ui/support_dialog.cpp
    src/ui/update_controller.cpp
    src/update/update_service.cpp
)

# System HTTPS stack: OBS does not ship Qt's TLS plugins on Windows or macOS, so
# QtNetwork cannot do HTTPS inside OBS (same approach as multi-chat and goal-bar).
if(OS_WINDOWS)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/net/net-win.cpp)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE winhttp)
elseif(OS_MACOS)
  enable_language(OBJCXX)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/net/net-mac.mm)
  target_link_libraries(
    ${CMAKE_PROJECT_NAME}
    PRIVATE "$<LINK_LIBRARY:FRAMEWORK,Foundation.framework>" "$<LINK_LIBRARY:FRAMEWORK,CoreFoundation.framework>"
  )
else()
  find_package(CURL REQUIRED)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/net/net-linux.cpp)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE CURL::libcurl)
endif()

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
