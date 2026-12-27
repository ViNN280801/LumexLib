cmake_minimum_required(VERSION 3.18)
project(Sensor LANGUAGES CXX)

find_package(LumexLib CONFIG REQUIRED)
if(NOT TARGET lumex::transport)
  message(FATAL_ERROR "Reinstall LumexLib with -DLUMEX_BUILD_TRANSPORT=ON")
endif()

get_target_property(features lumex::transport INTERFACE_COMPILE_DEFINITIONS)
if(NOT "LUMEX_TRANSPORT_WITH_FRAMING=1" IN_LIST features)
  message(FATAL_ERROR "Reinstall LumexLib with -DLUMEX_BUILD_FRAMING=ON")
endif()
if(NOT "LUMEX_TRANSPORT_WITH_PROTOCOL=1" IN_LIST features)
  message(FATAL_ERROR "Reinstall LumexLib with -DLUMEX_BUILD_PROTOCOL=ON")
endif()
if(NOT "LUMEX_TRANSPORT_WITH_TESTING=1" IN_LIST features)
  message(FATAL_ERROR "Reinstall LumexLib with -DLUMEX_TRANSPORT_WITH_TESTING=ON")
endif()

add_executable(sensor main.cpp)
target_link_libraries(sensor PRIVATE lumex::transport)
set_target_properties(sensor PROPERTIES
  CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
