cmake_minimum_required(VERSION 3.20)
project(esctool VERSION 1.1.4 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(PROBER_VERSION "${PROJECT_VERSION}")
set(PROBER_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
set(PROBER_VERSION_MINOR ${PROJECT_VERSION_MINOR})
set(PROBER_VERSION_PATCH ${PROJECT_VERSION_PATCH})
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/include/esctool/version.h.in
  ${CMAKE_CURRENT_BINARY_DIR}/include/esctool/version.h
)
include_directories(${CMAKE_CURRENT_BINARY_DIR}/include)

option(ESCTOOL_WITH_DESKTOP_TRANSPORT "Build desktop serial transport" ON)

if(ESCTOOL_WITH_DESKTOP_TRANSPORT)
  include(FetchContent)
  FetchContent_Declare(
    CSerialPort
    GIT_REPOSITORY https://github.com/itas109/CSerialPort.git
    GIT_TAG        v4.3.3
    GIT_SHALLOW    TRUE
  )
  set(CSERIALPORT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(CSERIALPORT_BUILD_TEST OFF CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(CSerialPort)
  set(CSERIALPORT_INCLUDE_DIR ${cserialport_SOURCE_DIR}/include)
endif()

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

add_library(esctool_core STATIC
  src/Log.cpp
  src/Utils.cpp
  src/MSP.cpp
  src/FourWay.cpp
  src/Bluejay.cpp
  src/BluejaySettings.cpp
  src/IntelHex.cpp
  src/Silabs.cpp
  src/Flasher.cpp
  src/C2Flasher.cpp
)

if(ESCTOOL_WITH_DESKTOP_TRANSPORT)
  target_sources(esctool_core PRIVATE src/transport/SerialCSerialPort.cpp)
  target_include_directories(esctool_core PRIVATE src/transport ${CSERIALPORT_INCLUDE_DIR})
  target_link_libraries(esctool_core PRIVATE libcserialport)
endif()
if(ESCTOOL_WITH_DESKTOP_TRANSPORT)
  add_executable(prober_cli src/flasher_main.cpp)
  set_target_properties(prober_cli PROPERTIES OUTPUT_NAME "prober")
  target_include_directories(prober_cli PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/transport
    ${CSERIALPORT_INCLUDE_DIR}
  )
  target_link_libraries(prober_cli PRIVATE libcserialport esctool_core)
endif()

if(MSVC)
  target_compile_options(esctool_core PRIVATE /W4)
  if(TARGET prober_cli)
    target_compile_options(prober_cli PRIVATE /W4)
  endif()
else()
  target_compile_options(esctool_core PRIVATE -Wall -Wextra -Wpedantic)
  if(TARGET prober_cli)
    target_compile_options(prober_cli PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(WIN32)
  target_link_libraries(esctool_core PRIVATE setupapi)
endif()

if(MINGW AND TARGET prober_cli)
  target_link_options(prober_cli PRIVATE -static-libgcc -static-libstdc++ -Wl,-Bstatic,--whole-archive -lwinpthread -Wl,--no-whole-archive,-Bdynamic)
endif()

option(BUILD_GUI "Build native Qt GUI" ON)
if(BUILD_GUI)
  if(NOT ESCTOOL_WITH_DESKTOP_TRANSPORT)
    message(FATAL_ERROR "BUILD_GUI requires ESCTOOL_WITH_DESKTOP_TRANSPORT=ON")
  endif()
  add_subdirectory(gui)
  add_subdirectory(gui_launcher)
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(bluejay_settings_test
    tests/BluejaySettingsTest.cpp
    src/BluejaySettings.cpp
  )
  target_include_directories(bluejay_settings_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
  add_test(NAME bluejay_settings COMMAND bluejay_settings_test)
endif()
