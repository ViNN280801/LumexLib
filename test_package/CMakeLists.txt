cmake_minimum_required(VERSION 3.16)
project(LumexLibTestPackage LANGUAGES CXX)

find_package(LumexLib REQUIRED CONFIG)

add_executable(lumex_consumer main.cpp)
target_link_libraries(lumex_consumer PRIVATE lumex::fmt lumex::string lumex::unicode lumex::xml)
target_compile_features(lumex_consumer PRIVATE cxx_std_17)

if(DEFINED LUMEX_TEST_EXPECT_HID)
    if(LUMEX_TEST_EXPECT_HID AND NOT TARGET lumex::3rdparty_hidapi)
        message(FATAL_ERROR "The Linux HID package lacks the hidapi component")
    elseif(NOT LUMEX_TEST_EXPECT_HID AND TARGET lumex::3rdparty_hidapi)
        message(FATAL_ERROR "The Linux package exports hidapi with HID disabled")
    endif()
    target_link_libraries(lumex_consumer PRIVATE lumex::transport)
    target_compile_definitions(lumex_consumer PRIVATE
        LUMEX_TEST_EXPECT_HID=$<BOOL:${LUMEX_TEST_EXPECT_HID}>)
endif()
