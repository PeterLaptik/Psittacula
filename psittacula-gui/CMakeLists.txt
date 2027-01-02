cmake_minimum_required(VERSION 3.25)
project(${PSITTACULA_GUI})

# This sub-module is only reached when NO_GUI is OFF (see root CMakeLists.txt),
# but guard it again in case someone adds this directory directly.
if(NO_GUI)
    message(STATUS "${PSITTACULA_GUI}: NO_GUI is ON, sub-module disabled")
    return()
endif()

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# wxWidgets dependency
# Components:
#  core, base - minimal wx application / windowing (incl. wxTreeCtrl, used by ProjectTreeCtrl)
#  aui        - wxAUI (dockable panes, wxAuiNotebook) used for the main layout
#  html       - wxHtmlWindow, used to render Markdown (rendered to HTML via md4c) in dialogue tabs
find_package(wxWidgets MODULE REQUIRED COMPONENTS core base aui html)
include(${wxWidgets_USE_FILE})

# md4c dependency - Markdown -> HTML conversion for the
# dialogue history view (MarkdownRenderer).
find_package(md4c CONFIG REQUIRED)

set(SRC_DIR ./src)

set(GUI_SOURCES
    ${SRC_DIR}/main.cpp
    ${SRC_DIR}/main_frame.h
    ${SRC_DIR}/main_frame.cpp
    ${SRC_DIR}/project_tree_ctrl.h
    ${SRC_DIR}/project_tree_ctrl.cpp
    ${SRC_DIR}/markdown_renderer.h
    ${SRC_DIR}/markdown_renderer.cpp
    ${SRC_DIR}/dialogue_tab.h
    ${SRC_DIR}/dialogue_tab.cpp
    ${SRC_DIR}/welcome_tab.h
    ${SRC_DIR}/welcome_tab.cpp
    ${SRC_DIR}/file_editor_tab.h
    ${SRC_DIR}/file_editor_tab.cpp
    ${SRC_DIR}/about_dialogue.h
    ${SRC_DIR}/about_dialogue.cpp
    ${SRC_DIR}/app.h
    ${SRC_DIR}/app.cpp
)

if(WIN32)
    list(APPEND GUI_SOURCES ${SRC_DIR}/app.rc)
endif()

add_executable(${PSITTACULA_GUI_NAME} WIN32 ${GUI_SOURCES})

target_compile_definitions(${PSITTACULA_GUI_NAME} PRIVATE
    PSITTACULA_APP_VERSION="${A_VERSION}"
    RC_VERSION_MAJOR=${A_VERSION_MAJOR}
    RC_VERSION_MINOR=${A_VERSION_MINOR}
    RC_VERSION_PATCH=${A_VERSION_PATCH}
    RC_FILE_VERSION="${A_VERSION}.0"
    RC_ORIGINAL_FILENAME="${PSITTACULA_GUI_NAME}.exe"
)

set_target_properties(${PSITTACULA_GUI_NAME}
    PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY ${OUTPUT_ARCH_PATH}
    LIBRARY_OUTPUT_DIRECTORY ${OUTPUT_LIB_PATH}
    RUNTIME_OUTPUT_DIRECTORY ${OUTPUT_RUNTIME_PATH}
    VS_DEBUGGER_WORKING_DIRECTORY ${OUTPUT_RUNTIME_PATH}
)

target_link_directories(${PSITTACULA_GUI_NAME} PRIVATE ${OUTPUT_LIB_PATH})

set(CLI_INCLUDE ../${PSITTACULA_CLI}/include)
set(TOOLS_INCLUDE ../${PSITTACULA_TOOLS}/include)

target_include_directories(${PSITTACULA_GUI_NAME} PRIVATE ${CLI_INCLUDE})
target_include_directories(${PSITTACULA_GUI_NAME} PRIVATE ${TOOLS_INCLUDE})

target_link_libraries(${PSITTACULA_GUI_NAME} PRIVATE ${PSITTACULA_CLI_NAME})
target_link_libraries(${PSITTACULA_GUI_NAME} PRIVATE ${PSITTACULA_TOOLS_NAME})
target_link_libraries(${PSITTACULA_GUI_NAME} PRIVATE Threads::Threads)
target_link_libraries(${PSITTACULA_GUI_NAME} PRIVATE ${wxWidgets_LIBRARIES})
target_link_libraries(${PSITTACULA_GUI_NAME} PRIVATE md4c::md4c md4c::md4c-html)

# Install rules
include(GNUInstallDirs)
install(TARGETS ${PSITTACULA_GUI_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
