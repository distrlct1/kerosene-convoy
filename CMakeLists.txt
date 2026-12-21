cmake_minimum_required(VERSION 3.21)
project(ConvoyEscort LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(KEROSENE_SDK "${CMAKE_CURRENT_SOURCE_DIR}/third_party/Kerosene")
set(VICEHOOK_SDK "${KEROSENE_SDK}/sdk/vicehook")

add_executable(selftest
    tests/selftest.cpp
    src/convoy_math.cpp
    src/config_store.cpp
    src/diagnostics.cpp
    src/spawn_manager.cpp
    src/convoy_brain.cpp
)
target_include_directories(selftest PRIVATE src)
target_compile_definitions(selftest PRIVATE _CRT_SECURE_NO_WARNINGS)

if(MSVC)
    target_compile_options(selftest PRIVATE /O2 /EHsc /MT /utf-8 /W3 /Brepro)
endif()

if(EXISTS "${KEROSENE_SDK}/include/kerosene_addon.h" AND EXISTS "${VICEHOOK_SDK}/inc/natives.h")
    add_library(ConvoyEscort SHARED
        src/addon_entry.cpp
        src/convoy_math.cpp
        src/config_store.cpp
        src/diagnostics.cpp
        src/spawn_manager.cpp
        src/convoy_brain.cpp
        src/native_adapter.cpp
        src/order_input.cpp
        src/hud_widgets.cpp
        src/ui_menu.cpp
    )
    set_target_properties(ConvoyEscort PROPERTIES SUFFIX ".asi")
    target_include_directories(ConvoyEscort PRIVATE
        src
        "${KEROSENE_SDK}/include"
        "${VICEHOOK_SDK}/inc"
    )
    target_compile_definitions(ConvoyEscort PRIVATE _CRT_SECURE_NO_WARNINGS CONVOY_WITH_VICEHOOK)
    if(MSVC)
        target_compile_options(ConvoyEscort PRIVATE /O2 /EHsc /MT /utf-8 /W3 /Brepro)
        target_link_libraries(ConvoyEscort PRIVATE
            "${CMAKE_CURRENT_BINARY_DIR}/ViceHook.lib"
            user32
            gdi32
        )
    endif()
endif()
