cmake_minimum_required(VERSION 3.20)
project(reaper_clip_launcher VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(REAPER_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sdk" CACHE PATH "Path to REAPER SDK and WDL headers")

if(NOT EXISTS "${REAPER_SDK_DIR}/reaper_plugin.h")
    message(WARNING "REAPER SDK headers not found at ${REAPER_SDK_DIR}. Pass -DREAPER_SDK_DIR=/path/to/reaper-sdk when configuring.")
endif()

if(APPLE)
    enable_language(OBJCXX)
    add_library(reaper_clip_launcher MODULE
        src/clip_launcher_ext.cpp
        src/clip_launcher_mac.mm
    )
    set_target_properties(reaper_clip_launcher PROPERTIES
        PREFIX ""
        SUFFIX ".dylib"
        OSX_ARCHITECTURES "arm64"
    )
    target_compile_definitions(reaper_clip_launcher PRIVATE SWELL_PROVIDED_BY_APP)
    target_link_libraries(reaper_clip_launcher PRIVATE "-framework Cocoa")
    target_link_options(reaper_clip_launcher PRIVATE "-undefined" "dynamic_lookup")
elseif(WIN32)
    add_library(reaper_clip_launcher MODULE
        src/clip_launcher_ext.cpp
    )
    target_compile_definitions(reaper_clip_launcher PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    set_target_properties(reaper_clip_launcher PROPERTIES
        PREFIX ""
        SUFFIX ".dll"
    )
else()
    add_library(reaper_clip_launcher MODULE
        src/clip_launcher_ext.cpp
    )
    set_target_properties(reaper_clip_launcher PROPERTIES
        PREFIX ""
        SUFFIX ".so"
    )
    target_compile_definitions(reaper_clip_launcher PRIVATE SWELL_PROVIDED_BY_APP)
endif()

target_include_directories(reaper_clip_launcher PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${REAPER_SDK_DIR}"
    "${REAPER_SDK_DIR}/WDL"
    "${REAPER_SDK_DIR}/WDL/swell"
)
