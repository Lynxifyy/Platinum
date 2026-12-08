cmake_minimum_required(VERSION 3.22)
project(Platinum LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PLATINUM_BUILD_NATIVE_MOD "Build the preload-native libplatinum.so" ON)
option(PLATINUM_BUILD_LEGACY "Build the retired .universe scaffold (host only)" OFF)

# The Rust core is a static library. Either point PLATINUM_CORE_LIB at an existing
# libplatinum_core.a, or let this file drive cargo (the default when cargo is on PATH).
set(PLATINUM_CORE_LIB "" CACHE FILEPATH "Prebuilt libplatinum_core.a (empty = build with cargo)")

if(PLATINUM_BUILD_NATIVE_MOD)
    set(PLATINUM_NATIVE_SOURCES
        native/src/PlatinumNative.cpp
        native/src/HookRuntime.cpp
        native/src/PacingHooks.cpp
        native/src/InputHooks.cpp
        native/src/Effects.cpp
        native/src/Hud.cpp
        native/src/Modules.cpp
    )

    add_library(platinum_native SHARED ${PLATINUM_NATIVE_SOURCES})
    set_target_properties(platinum_native PROPERTIES
        OUTPUT_NAME platinum
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
    target_include_directories(platinum_native PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/native/include"
        "${CMAKE_CURRENT_LIST_DIR}/native/src"
    )
    target_compile_options(platinum_native PRIVATE
        -Wall -Wextra -Wpedantic
        -ffunction-sections -fdata-sections
    )

    # --- Rust core -----------------------------------------------------------------------
    if(PLATINUM_CORE_LIB)
        set(PLATINUM_CORE_ARCHIVE "${PLATINUM_CORE_LIB}")
        if(NOT EXISTS "${PLATINUM_CORE_ARCHIVE}")
            message(FATAL_ERROR "PLATINUM_CORE_LIB does not exist: ${PLATINUM_CORE_ARCHIVE}")
        endif()
    else()
        find_program(CARGO_EXECUTABLE cargo HINTS "$ENV{HOME}/.cargo/bin" /usr/local/bin)
        if(NOT CARGO_EXECUTABLE)
            message(FATAL_ERROR
                "cargo was not found. Install Rust (rustup) or pass -DPLATINUM_CORE_LIB=/path/libplatinum_core.a")
        endif()

        if(ANDROID_ABI STREQUAL "arm64-v8a")
            set(PLATINUM_RUST_TARGET "aarch64-linux-android")
        elseif(ANDROID_ABI STREQUAL "x86_64")
            set(PLATINUM_RUST_TARGET "x86_64-linux-android")
        else()
            message(FATAL_ERROR "Platinum supports arm64-v8a only (got ${ANDROID_ABI})")
        endif()

        string(TOUPPER "${PLATINUM_RUST_TARGET}" PLATINUM_RUST_TARGET_UPPER)
        string(REPLACE "-" "_" PLATINUM_RUST_ENV "${PLATINUM_RUST_TARGET_UPPER}")

        set(PLATINUM_CORE_ARCHIVE
            "${CMAKE_CURRENT_LIST_DIR}/core/target/${PLATINUM_RUST_TARGET}/release/libplatinum_core.a")

        file(GLOB_RECURSE PLATINUM_RUST_SOURCES CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_LIST_DIR}/core/src/*.rs"
            "${CMAKE_CURRENT_LIST_DIR}/core/Cargo.toml")

        add_custom_command(
            OUTPUT "${PLATINUM_CORE_ARCHIVE}"
            COMMAND ${CMAKE_COMMAND} -E env
                "CARGO_TARGET_${PLATINUM_RUST_ENV}_LINKER=${CMAKE_C_COMPILER}"
                "CC_${PLATINUM_RUST_TARGET}=${CMAKE_C_COMPILER}"
                "AR_${PLATINUM_RUST_TARGET}=${CMAKE_AR}"
                "${CARGO_EXECUTABLE}" build --release
                    --manifest-path "${CMAKE_CURRENT_LIST_DIR}/core/Cargo.toml"
                    --target "${PLATINUM_RUST_TARGET}"
            DEPENDS ${PLATINUM_RUST_SOURCES}
            WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/core"
            COMMENT "Building platinum_core (Rust) for ${PLATINUM_RUST_TARGET}"
            VERBATIM
        )
        add_custom_target(platinum_core_rust DEPENDS "${PLATINUM_CORE_ARCHIVE}")
        add_dependencies(platinum_native platinum_core_rust)
    endif()

    target_link_libraries(platinum_native PRIVATE "${PLATINUM_CORE_ARCHIVE}")

    if(ANDROID)
        find_library(LOG_LIB log)
        find_library(DL_LIB dl)
        find_library(M_LIB m)
        foreach(lib ${LOG_LIB} ${DL_LIB} ${M_LIB})
            if(lib)
                target_link_libraries(platinum_native PRIVATE "${lib}")
            endif()
        endforeach()
        # The SDK's pl:: symbols are resolved from the client's resident libsweetloader.so.
        target_link_options(platinum_native PRIVATE
            -Wl,--unresolved-symbols=ignore-all
            -Wl,--gc-sections
            -Wl,--exclude-libs,libplatinum_core.a
        )
    endif()
endif()

# The legacy .universe scaffold is kept buildable for the host test only. It shares nothing with
# the native mod and is off by default.
if(PLATINUM_BUILD_LEGACY)
    set(PLATINUM_LEGACY_SOURCES
        src/RuntimeGuard.cpp
        src/ModFeatures.cpp
        src/ModMenuUI.cpp
        third_party/imgui/imgui.cpp
        third_party/imgui/imgui_draw.cpp
        third_party/imgui/imgui_tables.cpp
        third_party/imgui/imgui_widgets.cpp
    )
    add_library(platinum_legacy OBJECT ${PLATINUM_LEGACY_SOURCES})
    set_target_properties(platinum_legacy PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(platinum_legacy PUBLIC
        "${CMAKE_CURRENT_LIST_DIR}/include"
        "${CMAKE_CURRENT_LIST_DIR}/src"
        "${CMAKE_CURRENT_LIST_DIR}/third_party/imgui"
    )
    if(NOT ANDROID)
        enable_testing()
        add_executable(platinum_host_test
            tests/host_smoke_test.cpp
            src/UniverseEntry.cpp
            $<TARGET_OBJECTS:platinum_legacy>
        )
        target_link_libraries(platinum_host_test PRIVATE platinum_legacy)
        add_test(NAME platinum_host_test COMMAND platinum_host_test)
    endif()
endif()
