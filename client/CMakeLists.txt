cmake_minimum_required(VERSION 3.16)
project(ppw_client LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOUIC OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network WebSockets Multimedia Test)
find_package(Threads REQUIRED)
find_path(MGBA_INCLUDE_DIR mgba/core/core.h HINTS "${MGBA_ROOT}/include" ENV MGBA_ROOT)
# En Windows mGBA instala la biblioteca en la raíz del prefijo.
find_library(MGBA_LIBRARY NAMES mgba HINTS "${MGBA_ROOT}/lib" "${MGBA_ROOT}" ENV MGBA_ROOT)
if(NOT MGBA_INCLUDE_DIR OR NOT MGBA_LIBRARY)
  message(FATAL_ERROR "libmgba no encontrada: pase -DMGBA_ROOT=<prefijo de instalación>")
endif()

add_library(ppw_client_core STATIC
  link/link_pipe.cpp
  emulator/core.cpp
  emulator/core.h
  emulator/link_cable.cpp
  emulator/link_cable.h
  package-manager/verify.cpp
  package-manager/verify.h
  package-manager/patch.cpp
  package-manager/patch.h
  application/saves.cpp
  application/saves.h
  ../adapters/gba/gen3/gen3_adapter.h
  ../adapters/gba/gen3/gen3_adapter.cpp
  games/profile.h
  games/catalog.cpp
  games/catalog.h
  networking/session.cpp
  networking/session.h
  networking/websocket_client.cpp
  networking/websocket_client.h
  rendering/camera.cpp
  rendering/camera.h
  rendering/remote_players.cpp
  rendering/remote_players.h
  rendering/sprite_extractor.cpp
  rendering/sprite_extractor.h
  rendering/sprite_overlay.cpp
  rendering/sprite_overlay.h)
qt6_add_resources(CATALOG_RESOURCES games/catalog.qrc)
target_sources(ppw_client_core PRIVATE ${CATALOG_RESOURCES})
target_include_directories(ppw_client_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/.. ${CMAKE_CURRENT_SOURCE_DIR} ${MGBA_INCLUDE_DIR})
target_compile_definitions(ppw_client_core PUBLIC ENABLE_VFS ENABLE_DIRECTORIES)
target_link_libraries(ppw_client_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::WebSockets ${MGBA_LIBRARY} Threads::Threads)
if(WIN32)
  target_link_libraries(ppw_client_core PUBLIC ws2_32 shlwapi shell32 ole32 uuid)
endif()

qt6_wrap_ui(MAIN_WINDOW_UI_H ui/MainWindow.ui)
qt6_add_resources(THEME_RESOURCES ui/theme.qrc)
add_executable(ppw_client
  application/main.cpp
  rendering/name_labels.cpp
  ${THEME_RESOURCES}
  ${MAIN_WINDOW_UI_H})
target_include_directories(ppw_client PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(ppw_client PRIVATE ppw_client_core Qt6::Widgets Qt6::Multimedia)
# El workflow de release pasa la versión de la etiqueta.
set(PPW_VERSION "0.4.0" CACHE STRING "Versión del cliente")
target_compile_definitions(ppw_client PRIVATE PPW_VERSION="${PPW_VERSION}")

enable_testing()
add_executable(emulator_test ../tests/client/emulator_test.cpp)
target_link_libraries(emulator_test PRIVATE ppw_client_core Qt6::Test)
add_test(NAME emulator_test COMMAND emulator_test)

add_executable(saves_test ../tests/client/saves_test.cpp)
target_link_libraries(saves_test PRIVATE ppw_client_core Qt6::Test)
add_test(NAME saves_test COMMAND saves_test)

add_executable(presence_test ../tests/client/presence_test.cpp)
target_link_libraries(presence_test PRIVATE ppw_client_core Qt6::Test)
add_test(NAME presence_test COMMAND presence_test)

add_executable(websocket_client_test ../tests/client/websocket_client_test.cpp)
target_link_libraries(websocket_client_test PRIVATE ppw_client_core Qt6::Test)
add_test(NAME websocket_client_test COMMAND websocket_client_test)

add_executable(gen3_adapter_test ../tests/adapters/gen3_adapter_test.cpp)
target_link_libraries(gen3_adapter_test PRIVATE ppw_client_core Qt6::Test)
add_test(NAME gen3_adapter_test COMMAND gen3_adapter_test)

add_executable(sprite_overlay_test ../tests/client/sprite_overlay_test.cpp rendering/name_labels.cpp)
target_link_libraries(sprite_overlay_test PRIVATE ppw_client_core Qt6::Gui Qt6::Test)
add_test(NAME sprite_overlay_test COMMAND sprite_overlay_test)
# Dibuja texto: necesita QGuiApplication, pero no una pantalla.

add_executable(catalog_test ../tests/client/catalog_test.cpp)
target_link_libraries(catalog_test PRIVATE ppw_client_core Qt6::Gui Qt6::Test)
add_test(NAME catalog_test COMMAND catalog_test)

add_executable(patch_test ../tests/client/patch_test.cpp)
target_link_libraries(patch_test PRIVATE ppw_client_core Qt6::Test)
add_test(NAME patch_test COMMAND patch_test)

add_executable(link_pipe_test ../tests/client/link_pipe_test.cpp)
target_link_libraries(link_pipe_test PRIVATE ppw_client_core Qt6::Test)
add_test(NAME link_pipe_test COMMAND link_pipe_test)

add_executable(direct_start_test ../tests/client/direct_start_test.cpp)
target_link_libraries(direct_start_test PRIVATE ppw_client_core Qt6::Test)
add_test(NAME direct_start_test COMMAND direct_start_test)

add_executable(link_cable_test ../tests/client/link_cable_test.cpp)
target_link_libraries(link_cable_test PRIVATE ppw_client_core Qt6::Test)
add_test(NAME link_cable_test COMMAND link_cable_test)

add_executable(ui_test ../tests/client/ui_test.cpp rendering/name_labels.cpp ${THEME_RESOURCES} ${MAIN_WINDOW_UI_H})
target_include_directories(ui_test PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(ui_test PRIVATE ppw_client_core Qt6::Widgets Qt6::Multimedia Qt6::Test)
add_test(NAME ui_test COMMAND ui_test)
  # Sin pantalla (servidores de compilación) Qt aborta.
  get_directory_property(ppw_tests TESTS)
  set_tests_properties(${ppw_tests} PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

if(APPLE)
  set_target_properties(ppw_client PROPERTIES MACOSX_BUNDLE ON
    OUTPUT_NAME "Pokemon Private Worlds"
    MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.mvalentne.pokemonprivateworlds"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PPW_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PPW_VERSION}")
  target_link_libraries(ppw_client_core PUBLIC "-framework CoreFoundation")
endif()

if(WIN32)
  enable_language(RC)
  set_target_properties(ppw_client PROPERTIES WIN32_EXECUTABLE ON)
  target_sources(ppw_client PRIVATE windows/app.rc)
  # El manifiesto pone el proceso en UTF-8: sin él, las rutas con tildes o ñ
  # no se abren. Los tests llevan el mismo para comprobarlo.
  get_property(ppw_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
  foreach(ppw_target IN LISTS ppw_targets)
    if(ppw_target MATCHES "_test$")
      target_sources(${ppw_target} PRIVATE windows/test.rc)
    endif()
  endforeach()
endif()
