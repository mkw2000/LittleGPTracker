cmake_minimum_required(VERSION 3.20)

project(PiggyPlugin VERSION 0.1.0 LANGUAGES C CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PIGGY_BUILD_PLUGIN "Build the Piggy audio plugin" ON)
option(PIGGY_BUILD_TESTS "Build Piggy host-core tests" ON)

if(PIGGY_BUILD_PLUGIN)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/DPF/CMakeLists.txt")
        message(FATAL_ERROR
            "DPF is missing. Run: git submodule update --init --recursive")
    endif()

    add_subdirectory(third_party/DPF)
endif()

add_subdirectory(plugin)
