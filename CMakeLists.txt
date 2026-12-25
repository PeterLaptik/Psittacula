cmake_minimum_required(VERSION 3.25)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
        "In-source builds are not allowed.\n"
        "Configure out-of-source, e.g.:\n"
        "    cmake -S . -B Build/devel \n"
        "    cmake --build Build/devel --config Debug")
endif()

project(Psittacula)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Project output paths: %root_project_dir%/Build/*
set(OUTPUT_DIR_PATH ${CMAKE_CURRENT_SOURCE_DIR}/Build/${CMAKE_BUILD_TYPE}) 
set(OUTPUT_RUNTIME_PATH ${OUTPUT_DIR_PATH}/bin)
set(OUTPUT_LIB_PATH ${OUTPUT_DIR_PATH}/lib)
set(OUTPUT_ARCH_PATH ${OUTPUT_DIR_PATH}/lib)
set(OUTPUT_SHARE_PATH ${OUTPUT_DIR_PATH}/share)
set(PACKAGE_PATH ${OUTPUT_DIR_PATH}/package)
message(STATUS "Project build dir path: ./${OUTPUT_DIR_PATH}")

# Additional local modules-helpers
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake/modules")
include(FsUtils)    # reading variables from text files

# Project settings files
set(PROJECT_VERSION_FILENAME version.txt)

# Read settings files
read_variables_from_file(${PROJECT_VERSION_FILENAME})
set(A_VERSION ${A_VERSION_MAJOR}.${A_VERSION_MINOR}.${A_VERSION_PATCH})
message(STATUS "Project version: ${A_VERSION}")

# Dependencies
message(STATUS "Searching dependencies in ${CMAKE_PREFIX_PATH}")

find_package(ZLIB REQUIRED)
find_package(CURL REQUIRED)
find_package(RapidJSON REQUIRED)
find_package(Threads REQUIRED)

# Project contents
# Sub-projects names
set(PSITTACULA_TUI psittacula-tui)
set(PSITTACULA_CLI psittacula-cli)
set(PSITTACULA_TOOLS psittacula-tools)
set(PSITTACULA_GUI psittacula-gui)

# Output file names
set(PSITTACULA_TUI_NAME psittacula-${A_VERSION})
set(PSITTACULA_CLI_NAME psittacula-cli-${A_VERSION})
set(PSITTACULA_TOOLS_NAME psittacula-tools-${A_VERSION})
set(PSITTACULA_GUI_NAME psittacula-gui-${A_VERSION})

# psittacula-gui (GUI client, wxWidgets) can be turned off with -DNO_GUI=ON
option(NO_GUI "Disable building the GUI client (psittacula-gui / wxWidgets)" OFF)

# Sub projects
add_subdirectory(${PSITTACULA_TUI})
add_subdirectory(${PSITTACULA_CLI})
add_subdirectory(${PSITTACULA_TOOLS})

if(NOT NO_GUI)
    add_subdirectory(${PSITTACULA_GUI})
else()
    message(STATUS "NO_GUI is ON: skipping ${PSITTACULA_GUI} sub-module")
endif()

# Engine unit tests (optional: add with -DPSITTACULA_BUILD_TESTS=ON)
option(PSITTACULA_BUILD_TESTS "Build the engine unit tests" OFF)
if(PSITTACULA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

