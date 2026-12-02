cmake_minimum_required(VERSION 3.22)
project(Platinum LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PLATINUM_BUILD_TESTS "Build the host-side smoke test" OFF)
option(PLATINUM_BUILD_NATIVE_MOD "Build the preload-native libplatinum.so" ON)
option(PLATINUM_BUILD_UNIVERSE "Build the legacy .universe libplatinum_universe.so" ON)

# The legacy scaffold (ImGui menu, feature config, launcher check) is kept for
# the host test and for anyone still building the .universe variant.
set(PLATINUM_CORE_SOURCES
    src/RuntimeGuard.cpp
    src/ModFeatures.cpp
    src/ModMenuUI.cpp
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
)

if(PLATINUM_BUILD_UNIVERSE OR PLATINUM_BUILD_TESTS)
    add_library(platinum_core OBJECT ${PLATINUM_CORE_SOURCES})
    set_target_properties(platinum_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(platinum_core PUBLIC
        "${CMAKE_CURRENT_LIST_DIR}/include"
        "${CMAKE_CURRENT_LIST_DIR}/src"
        "${CMAKE_CURRENT_LIST_DIR}/third_party/imgui"
    )
endif()

if(PLATINUM_BUILD_UNIVERSE)
    add_library(platinum_universe SHARED
        src/UniverseEntry.cpp
        $<TARGET_OBJECTS:platinum_core>
    )
    set_target_properties(platinum_universe PROPERTIES OUTPUT_NAME platinum_universe)
    target_link_libraries(platinum_universe PRIVATE platinum_core)

    if(DEFINED SWEETLOADER_ANDROID_ROOT AND EXISTS "${SWEETLOADER_ANDROID_ROOT}/include/pl/Mod.hpp")
        target_compile_definitions(platinum_universe PRIVATE CARAMEL_HAS_SWEETLOADER=1)
        target_include_directories(platinum_universe PRIVATE "${SWEETLOADER_ANDROID_ROOT}/include")
    endif()

    if(ANDROID)
        target_link_options(platinum_universe PRIVATE -Wl,--unresolved-symbols=ignore-all)
    endif()
endif()

# The real mod: a preload-native shared library loaded by ModNativeLoader. It
# resolves every pl:: symbol from the client's resident libsweetloader.so, so it
# is linked with unresolved symbols allowed and does not link the SDK at build
# time. See native/src/PlatinumNative.cpp for the feature list.
if(PLATINUM_BUILD_NATIVE_MOD)
    add_library(platinum_native SHARED
        native/src/PlatinumNative.cpp
    )
    set_target_properties(platinum_native PROPERTIES
        OUTPUT_NAME platinum
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
    target_include_directories(platinum_native PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/native/include"
    )
    target_compile_options(platinum_native PRIVATE
        -Wall -Wextra -Wpedantic
        -ffunction-sections -fdata-sections
    )
    if(ANDROID)
        target_link_options(platinum_native PRIVATE
            -Wl,--unresolved-symbols=ignore-all
            -Wl,--gc-sections
        )
    endif()
endif()

if(ANDROID)
    find_library(LOG_LIB log)
    find_library(DL_LIB dl)
    foreach(target platinum_universe platinum_native)
        if(TARGET ${target})
            if(LOG_LIB)
                target_link_libraries(${target} PRIVATE "${LOG_LIB}")
            endif()
            if(DL_LIB)
                target_link_libraries(${target} PRIVATE "${DL_LIB}")
            endif()
        endif()
    endforeach()
endif()

if(PLATINUM_BUILD_TESTS AND NOT ANDROID)
    enable_testing()
    add_executable(platinum_host_test
        tests/host_smoke_test.cpp
        src/UniverseEntry.cpp
        $<TARGET_OBJECTS:platinum_core>
    )
    target_link_libraries(platinum_host_test PRIVATE platinum_core)
    add_test(NAME platinum_host_test COMMAND platinum_host_test)
endif()
