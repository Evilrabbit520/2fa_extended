cmake_minimum_required(VERSION 3.10)

project(2fa VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

add_executable(2fa
    main.cpp
    src/ProgressBar.cpp
)

target_include_directories(2fa PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(2fa PRIVATE TFA_VERSION="${PROJECT_VERSION}")
