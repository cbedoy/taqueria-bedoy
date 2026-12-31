cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Oldest supported macOS")

# Releases pass their version; other builds use the last release's tag.
set(TAQUERIA_VERSION "" CACHE STRING "Version to build, such as 1.2.3")
set(version "${TAQUERIA_VERSION}")
if(NOT version)
    execute_process(COMMAND git describe --tags --abbrev=0 --match "v[0-9]*"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE version OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    string(REGEX REPLACE "^v" "" version "${version}")
endif()
if(NOT version)
    set(version 0.1.0)
endif()
project(TaqueriaBedoy VERSION ${version} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(TAQUERIA_INSTALL "Copy the plugins to the user's plug-in folders after building" OFF)
set(TAQUERIA_JUCE_DIR "" CACHE PATH "Use this JUCE checkout instead of downloading it")

if(TAQUERIA_JUCE_DIR)
    add_subdirectory("${TAQUERIA_JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

enable_testing()
include(cmake/TaqueriaPlugin.cmake)

add_subdirectory(plugins/comal)
add_subdirectory(plugins/trompo)
add_subdirectory(plugins/milpa)
add_subdirectory(plugins/macha)
add_subdirectory(plugins/tortillera)
add_subdirectory(plugins/molcajete)
add_subdirectory(tests)
