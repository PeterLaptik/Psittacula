# Engine unit tests: no network, no UI; the only external dependency is
# header-only rapidjson (the CLI lib is deliberately partially compiled to
# avoid libcurl in the test target).
#
# rapidjson discovery, in order:
#   1. find_package(RapidJSON CONFIG)       - vcpkg toolchain / CMAKE_PREFIX_PATH
#   2. $VCPKG_ROOT environment variable     - the common case on this machine
#   3. tools/ dir next to the sources       - legacy in-tree layout
# Configure fails with a clear message if none works.

set(TEST_SOURCES
    test_main.cpp       # the zero-dependency harness entry point
    test_utf8_util.cpp
    test_chunk_processor.cpp
    test_dialogue_body.cpp
    test_dialogue_body_compress.cpp
    test_working_dir_sandbox.cpp
    test_run_command_sandbox.cpp
    test_text_splitter.cpp
    test_model_env_key.cpp
    test_project_memory_db.cpp
    test_skill_tools.cpp
)

# Engine sources under test (psittacula-cli; http_client.cpp is excluded:
# it would drag libcurl into the test binary)
set(CLI_ENGINE_SOURCES
    ../psittacula-cli/src/dialogue_body.cpp
    ../psittacula-cli/src/console_writer.cpp
    ../psittacula-cli/src/console_history.cpp
    ../psittacula-cli/src/working_dir.cpp
    ../psittacula-cli/src/context_info.cpp
    ../psittacula-cli/src/model.cpp
)

# Engine sources under test (psittacula-tui)
set(TUI_ENGINE_SOURCES
    ../psittacula-tui/src/text_splitter.cpp
)

# Tool sources under test: ProjectMemoryDb (lives in psittacula-tools, next
# to its memory tools) and the run_command process plumbing for the POSIX
# terminal-sandbox regression (tool_base.cpp is pulled in by
# RunCommandTool::GetEscapedJSONString; neither source needs libcurl)
set(TOOLS_ENGINE_SOURCES
    ../psittacula-tools/src/tool_base.cpp
    ../psittacula-tools/src/project_memory_db.cpp
    ../psittacula-tools/src/tool_run_command.cpp
    ../psittacula-tools/src/tool_project_memory_search.cpp
    ../psittacula-tools/src/tool_project_memory_store.cpp
    ../psittacula-tools/src/tool_project_task_manage.cpp
    ../psittacula-tools/src/tool_load_skill.cpp
    ../psittacula-tools/src/tool_read_skill_resource.cpp
)

add_executable(tests-psittacula ${TEST_SOURCES} ${CLI_ENGINE_SOURCES} ${TUI_ENGINE_SOURCES} ${TOOLS_ENGINE_SOURCES})

target_compile_features(tests-psittacula PRIVATE cxx_std_17)

# The test_memory_db_* sandbox directories are anchored to tests/sandboxes in
# the SOURCE tree via a compile-time define, so a test run never litters
# whatever CWD the binary was launched from and the last run's stores stay
# inspectable next to the test sources. The directory is git-ignored (see
# .gitignore): it is runtime debris, not source.
file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}" PS_TEST_SANDBOX_ROOT_DIR)
# Escaped quotes: the macro value must reach the compiler AS a string literal
# (unescaped quotes are consumed by the command line parser and the macro
# would expand to raw tokens like C:/path -> a syntax error)
target_compile_definitions(tests-psittacula PRIVATE
    PS_TEST_SANDBOX_ROOT=\"${PS_TEST_SANDBOX_ROOT_DIR}/sandboxes\"
)

target_include_directories(tests-psittacula PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    # src/ before include/: chunk_processor resided in BOTH dirs (the stale
    # include/ copy is removed now, the order is kept as a guard for the future)
    ../psittacula-cli/src
    ../psittacula-cli/include
    ../psittacula-tools/src         # tool_run_command.h lives next to its sources
    ../psittacula-tools/include     # project_memory_db.h lives next to the tools
    ../psittacula-tui/src          # TextSplitter header lives here
)

# --- rapidjson ---
find_package(RapidJSON CONFIG QUIET)

if(NOT RapidJSON_FOUND)
    if(DEFINED ENV{VCPKG_ROOT} AND EXISTS "$ENV{VCPKG_ROOT}/installed/x64-windows/include/rapidjson/document.h")
        set(RAPIDJSON_INCLUDE_DIR "$ENV{VCPKG_ROOT}/installed/x64-windows/include")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../tools/rapidjson/include/rapidjson/document.h")
        set(RAPIDJSON_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../tools/rapidjson/include")
    endif()
endif()

if(RapidJSON_FOUND)
    # vcpkg's config exports an interface target with include paths
    if(TARGET rapidjson)
        target_link_libraries(tests-psittacula PRIVATE rapidjson)
    elseif(RAPIDJSON_INCLUDE_DIRS)
        target_include_directories(tests-psittacula PRIVATE ${RAPIDJSON_INCLUDE_DIRS})
    endif()
elseif(DEFINED RAPIDJSON_INCLUDE_DIR)
    target_include_directories(tests-psittacula PRIVATE ${RAPIDJSON_INCLUDE_DIR})
    message(STATUS "tests-psittacula: rapidjson headers from ${RAPIDJSON_INCLUDE_DIR}")
else()
    message(FATAL_ERROR
        "rapidjson not found for tests-psittacula.\n"
        "Configure with the vcpkg toolchain (as the main build does) or set VCPKG_ROOT.")
endif()

set_target_properties(tests-psittacula PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${OUTPUT_RUNTIME_PATH}
)

# CTest registration: the FreeBSD port sets TEST_TARGET=test, which runs
# CTest ("make test" in the build dir). Without add_test() CTest would report
# "No tests were found!!!" and fail the port's test phase.
add_test(NAME psittacula-engine COMMAND tests-psittacula)
