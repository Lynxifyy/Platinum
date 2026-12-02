cmake_minimum_required(VERSION 3.22)
project(Platinum LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PLATINUM_BUILD_TESTS "Build the host-side smoke test" OFF)

set(PLATINUM_CORE_SOURCES
    src/RuntimeGuard.cpp
    src/ModFeatures.cpp
    src/ModMenuUI.cpp
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
)

add_library(platinum_core OBJECT ${PLATINUM_CORE_SOURCES})
set_target_properties(platinum_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(platinum_core PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${CMAKE_CURRENT_LIST_DIR}/src"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/imgui"
)

# The mod itself. src/UniverseEntry.cpp defines the three ABI entry points.
add_library(platinum SHARED
    src/UniverseEntry.cpp
    $<TARGET_OBJECTS:platinum_core>
)
target_link_libraries(platinum PRIVATE platinum_core)

# Optional integration with the SweetLoader native SDK. When its headers are
# available the mod also builds as a NativeMod and registers a menu module.
if(DEFINED SWEETLOADER_ANDROID_ROOT AND EXISTS "${SWEETLOADER_ANDROID_ROOT}/include/pl/Mod.hpp")
    target_compile_definitions(platinum PRIVATE CARAMEL_HAS_SWEETLOADER=1)
    target_include_directories(platinum PRIVATE "${SWEETLOADER_ANDROID_ROOT}/include")
endif()

if(ANDROID)
    find_library(LOG_LIB log)
    if(LOG_LIB)
        target_link_libraries(platinum PRIVATE "${LOG_LIB}")
    endif()
    # The host resolves game symbols at runtime; a few may stay unresolved at link time.
    target_link_options(platinum PRIVATE -Wl,--unresolved-symbols=ignore-all)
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
