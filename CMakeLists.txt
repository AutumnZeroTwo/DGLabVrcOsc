cmake_minimum_required(VERSION 3.21)
project(DGLabVrcOsc VERSION 1.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(Qt6 REQUIRED COMPONENTS Widgets Network WebSockets Bluetooth)
if(WIN32)
 get_target_property(bt_features Qt6::Bluetooth QT_ENABLED_PRIVATE_FEATURES)
 if(NOT "winrt_bt" IN_LIST bt_features)
  message(FATAL_ERROR "Windows BLE requires a Qt kit with WinRT Bluetooth (use Qt 6.7.2 MSVC x64).")
 endif()
endif()
set(app_sources
  src/main.cpp src/updater.cpp src/autostart.cpp src/heart.cpp
  src/bridge.cpp src/bluetooth/ble.cpp src/bluetooth/coyotev2.cpp src/bluetooth/coyotev3.cpp src/qrcodegen.cpp
)
qt_add_executable(DGLabVrcOsc WIN32 ${app_sources} src/assets/icon.rc)
target_include_directories(DGLabVrcOsc PRIVATE src/assets)
# Some localized MSVC toolchains emit /showIncludes in a different code page.
# Track project headers explicitly for Ninja builds on those systems.
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
 foreach(header IN ITEMS uikit.h bluetooth/blediagnostic.h bluetooth/coyote.h updater.h autostart.h heart.h pulsetray.h taskbarpulse.h bridge.h bluetooth/ble.h mapping.h singleinstance.h qrcodegen.hpp)
  set_property(SOURCE ${app_sources} APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/${header}")
 endforeach()
endif()
target_compile_definitions(DGLabVrcOsc PRIVATE DGLAB_VERSION="${PROJECT_VERSION}")
target_link_libraries(DGLabVrcOsc PRIVATE Qt6::Widgets Qt6::Network Qt6::WebSockets Qt6::Bluetooth ole32 shell32 uuid)
qt_add_resources(DGLabVrcOsc assets PREFIX "/" BASE src/assets FILES
  src/assets/BandPulse.png src/assets/data.json
  src/assets/DGLabVrcOsc.ico src/assets/osc_addresses.yml
)
if(MSVC)
 target_compile_options(DGLabVrcOsc PRIVATE /utf-8)
endif()
