cmake_minimum_required(VERSION 3.22)
project(couchsync VERSION 0.4.0 LANGUAGES CXX)

# App version shown in the UI and sent in hello.client. The release workflow overrides it
# with -DCOUCHSYNC_VERSION=x.y.z taken from the tag vX.Y.Z.
if(NOT COUCHSYNC_VERSION)
  set(COUCHSYNC_VERSION "${PROJECT_VERSION}")
endif()
message(STATUS "CouchSync version: ${COUCHSYNC_VERSION}")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(COUCHSYNC_BUILD_TESTS "Build the Qt-free unit tests" ON)
option(COUCHSYNC_BUILD_APP "Build the Qt app (requires Qt 6 and libmpv)" ON)

# ---- Qt-free core (must not depend on Qt) -------------------------------------
add_subdirectory(src/sync)

if(COUCHSYNC_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(NOT COUCHSYNC_BUILD_APP)
  return()
endif()

# ---- Qt ---------------------------------------------------------------------
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 OpenGL Network)
qt_standard_project_setup(REQUIRES 6.5)

# ---- headless sync simulator (console app; needs only Qt Core/Network, no libmpv) ---------
option(COUCHSYNC_BUILD_SIM "Build the headless sync simulator (couchsync_sim)" ON)
if(COUCHSYNC_BUILD_SIM)
  add_subdirectory(tools/sim)
endif()

if(COUCHSYNC_BUILD_TESTS)
  add_executable(test_room tests/test_room.cpp src/room/Room.h src/room/Room.cpp src/net/RelayCrypto.h src/net/RelayCrypto.cpp)
  target_include_directories(test_room PRIVATE src/room src/net)
  target_link_libraries(test_room PRIVATE Qt6::Core Qt6::Network)
  add_executable(test_update tests/test_update.cpp src/net/Releases.h)
  target_include_directories(test_update PRIVATE src/net)
  target_link_libraries(test_update PRIVATE Qt6::Core)
  if(MSVC)
    target_compile_options(test_room PRIVATE /utf-8 /W4)
    target_compile_options(test_update PRIVATE /utf-8 /W4)
  endif()
  add_test(NAME test_room COMMAND test_room)
  add_test(NAME test_update COMMAND test_update)
  if(WIN32) # find the Qt DLLs without deploying
    set_tests_properties(test_room test_update PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
  endif()
endif()

# ---- libmpv -----------------------------------------------------------------
set(MPV_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mpv" CACHE PATH
    "libmpv dev files (Windows: output of tools/fetch-mpv.ps1)")

if(WIN32)
  set(_mpv_dll "${MPV_DIR}/libmpv-2.dll")
  set(_mpv_lib "${MPV_DIR}/mpv.lib")
  foreach(_f "${_mpv_dll}" "${_mpv_lib}" "${MPV_DIR}/include/mpv/client.h")
    if(NOT EXISTS "${_f}")
      message(FATAL_ERROR "Missing ${_f}. Run client/tools/fetch-mpv.ps1 from a VS x64 dev shell, or set MPV_DIR.")
    endif()
  endforeach()
  add_library(mpv::mpv SHARED IMPORTED)
  set_target_properties(mpv::mpv PROPERTIES
    IMPORTED_IMPLIB   "${_mpv_lib}"
    IMPORTED_LOCATION "${_mpv_dll}"
    INTERFACE_INCLUDE_DIRECTORIES "${MPV_DIR}/include")
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(MPV REQUIRED IMPORTED_TARGET GLOBAL mpv)
  add_library(mpv::mpv ALIAS PkgConfig::MPV)
endif()

# ---- app --------------------------------------------------------------------
qt_add_executable(couchsync src/main.cpp)

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(resources/couchsync.png PROPERTIES QT_RESOURCE_ALIAS couchsync.png)

qt_add_qml_module(couchsync
  URI CouchSync
  VERSION 1.0
  QML_FILES
    qml/Main.qml
    qml/Theme.qml
    qml/Icon.qml
    qml/IconButton.qml
    qml/PushButton.qml
    qml/Bevel.qml
    qml/TitleBar.qml
    qml/CaptionButton.qml
    qml/TextInputField.qml
    qml/ToggleRow.qml
    qml/ThinSlider.qml
    qml/Sheet.qml
    qml/LibraryView.qml
    qml/PlayerBar.qml
    qml/TrackMenu.qml
    qml/SettingsSheet.qml
    qml/ShortcutsSheet.qml
    qml/RoomPanel.qml
    qml/ToastHost.qml
  RESOURCES
    resources/couchsync.png
  SOURCES
    src/player/MpvItem.h src/player/MpvItem.cpp
    src/player/Library.h src/player/Library.cpp
    src/player/SyncController.h src/player/SyncController.cpp
    src/platform/WindowFrame.h src/platform/WindowFrame.cpp
    src/net/RoomClient.h src/net/RoomClient.cpp
    src/net/RoomConn.h
    src/net/WsConn.h src/net/WsConn.cpp
    src/net/MqttConn.h src/net/MqttConn.cpp
    src/net/RelayCrypto.h src/net/RelayCrypto.cpp
    src/net/ReplayWindow.h
    src/net/RelayRoom.h src/net/RelayRoom.cpp
    src/net/SyncLog.h
    src/net/Releases.h
    src/net/UpdateChecker.h src/net/UpdateChecker.cpp
    src/room/Room.h src/room/Room.cpp
)
if(WIN32)
  target_sources(couchsync PRIVATE resources/couchsync.rc) # exe icon
  target_link_libraries(couchsync PRIVATE dwmapi ole32)
  # A media player, not a console program. --check-tls and --log-sync still write to redirected output.
  set_target_properties(couchsync PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_link_libraries(couchsync PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::OpenGL Qt6::Network mpv::mpv couchsync_sync)
# src/player and src/net are needed because the generated qmltyperegistrations.cpp includes headers by basename.
# (Qt WebSockets is not installed locally; src/net/WsConn is a small QSslSocket-based client with a QWebSocket-like API.)
target_include_directories(couchsync PRIVATE src src/player src/net src/platform)

target_compile_definitions(couchsync PRIVATE COUCHSYNC_VERSION_STR="${COUCHSYNC_VERSION}")

if(MSVC)
  target_compile_options(couchsync PRIVATE /utf-8 /W4)
endif()

# ---- Windows runtime deployment ----------------------------------------------
if(WIN32)
  option(COUCHSYNC_DEPLOY "Run windeployqt and copy libmpv next to the exe after build" ON)
  if(COUCHSYNC_DEPLOY)
    add_custom_command(TARGET couchsync POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              $<TARGET_FILE:mpv::mpv> $<TARGET_FILE_DIR:couchsync>
      COMMAND Qt6::windeployqt
              --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/qml" --no-translations
              $<TARGET_FILE:couchsync>
      COMMENT "Deploying Qt runtime and libmpv"
      VERBATIM)
  endif()
endif()
