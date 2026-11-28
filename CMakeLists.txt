# VulknaSTG_StageEditor - vstg_stage_editor
#
# Stage timeline / background / dialogue / character editor for the Vulkan STG
# ecosystem. The editor is a thin vstg::tools::ToolApplication on top of the
# Engine: no second renderer, no second ImGui copy, no SFML/SDL/Godot.
#
# Consuming the Engine:
#   1. Sibling checkout (default): -DVSTG_ENGINE_DIR=/path/to/VulkanSTG_Engine
#   2. Installed package:           -DVSTG_ENGINE_DIR=<empty> and
#                                   find_package(VulkanSTGEngine CONFIG COMPONENTS tools)
#
# The tool target requires the Engine's optional ImGui host (vstg::engine_tools).
cmake_minimum_required(VERSION 3.21)

project(vstg_stage_editor
    VERSION 1.0.0
    DESCRIPTION "Stage timeline / background / dialogue editor for the Vulkan STG ecosystem"
    HOMEPAGE_URL "https://github.com/vulkan-stg/VulkanSTG_Engine"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(GNUInstallDirs)

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(VSTG_STAGE_EDITOR_WARNINGS_AS_ERRORS "Treat editor compiler warnings as errors" OFF)

# When the Engine is added as a subproject, only build what the editor needs.
# These are declared before add_subdirectory() so the Engine's own option()
# defaults do not turn on tests/examples in this build.
set(VSTG_BUILD_TOOLS ON CACHE BOOL "Build the Engine's ImGui tool host (required by editors)")
set(VSTG_BUILD_TESTS OFF CACHE BOOL "Build the Engine test suite")
set(VSTG_BUILD_EXAMPLES OFF CACHE BOOL "Build the Engine examples")

set(VSTG_ENGINE_DIR "" CACHE PATH "Path to a VulkanSTG_Engine source checkout (defaults to the sibling folder)")

# ---------------------------------------------------------------------------
# Locate the Engine
# ---------------------------------------------------------------------------
if(NOT VSTG_ENGINE_DIR)
    get_filename_component(_vstg_sibling_engine "${CMAKE_CURRENT_SOURCE_DIR}/../VulkanSTG_Engine" ABSOLUTE)
    if(EXISTS "${_vstg_sibling_engine}/CMakeLists.txt")
        set(VSTG_ENGINE_DIR "${_vstg_sibling_engine}" CACHE PATH
            "Path to a VulkanSTG_Engine source checkout (defaults to the sibling folder)" FORCE)
    endif()
endif()

if(VSTG_ENGINE_DIR)
    get_filename_component(VSTG_ENGINE_DIR "${VSTG_ENGINE_DIR}" ABSOLUTE)
    if(EXISTS "${VSTG_ENGINE_DIR}/CMakeLists.txt")
        message(STATUS "vstg_stage_editor: using sibling Engine at ${VSTG_ENGINE_DIR}")
        add_subdirectory("${VSTG_ENGINE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/_vstg_engine" EXCLUDE_FROM_ALL)
    else()
        message(STATUS "vstg_stage_editor: '${VSTG_ENGINE_DIR}' has no CMakeLists.txt; "
                       "falling back to find_package(VulkanSTGEngine CONFIG COMPONENTS tools)")
    endif()
endif()

if(NOT TARGET vstg::engine_tools)
    find_package(VulkanSTGEngine CONFIG QUIET COMPONENTS tools)
endif()
if(NOT TARGET vstg::engine_tools)
    message(FATAL_ERROR
        "Could not find vstg::engine_tools.\n"
        "  - Set -DVSTG_ENGINE_DIR=/path/to/VulkanSTG_Engine (a checkout with CMakeLists.txt), or\n"
        "  - install VulkanSTGEngine and point CMAKE_PREFIX_PATH at its install prefix.\n"
        "The Engine must be configured with VSTG_BUILD_TOOLS=ON to provide the ImGui tool host.")
endif()

# ---------------------------------------------------------------------------
# Editor executable
# ---------------------------------------------------------------------------
add_executable(vstg_stage_editor
    src/main.cpp
    src/AppSupport.cpp
    src/Headless.cpp
    src/StageDocument.cpp
    src/StageEditorApp.cpp
    src/StageEditorDocuments.cpp
    src/Inspectors.cpp
    src/TimelineView.cpp)

add_executable(vstg::stage_editor ALIAS vstg_stage_editor)

target_compile_features(vstg_stage_editor PRIVATE cxx_std_17)
target_link_libraries(vstg_stage_editor PRIVATE vstg::engine_tools)
target_include_directories(vstg_stage_editor PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

set(VSTG_STAGE_EDITOR_VERSION "${PROJECT_VERSION}")
string(REPLACE "\\" "/" VSTG_STAGE_EDITOR_CONTENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets/content")
target_compile_definitions(vstg_stage_editor PRIVATE
    "VSTG_STAGE_EDITOR_VERSION=\"${VSTG_STAGE_EDITOR_VERSION}\""
    "VSTG_STAGE_EDITOR_SOURCE_CONTENT_DIR=\"${VSTG_STAGE_EDITOR_CONTENT_DIR}\"")

if(WIN32)
    target_compile_definitions(vstg_stage_editor PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

set_target_properties(vstg_stage_editor PROPERTIES
    OUTPUT_NAME "vstg_stage_editor"
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

function(vstg_stage_editor_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
        if(VSTG_STAGE_EDITOR_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(VSTG_STAGE_EDITOR_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

vstg_stage_editor_enable_warnings(vstg_stage_editor)

# Self-contained demo content: copied next to the executable so
# exe-dir/assets/content resolves when running from the build tree.
add_custom_command(TARGET vstg_stage_editor POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/content"
            "$<TARGET_FILE_DIR:vstg_stage_editor>/assets/content"
    COMMENT "Copying Stage Editor demo content to the build tree")

# ---------------------------------------------------------------------------
# Install
# ---------------------------------------------------------------------------
install(TARGETS vstg_stage_editor RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/content"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/vstg_stage_editor")

# ---------------------------------------------------------------------------
# Convenience targets mirroring the documented commands
# ---------------------------------------------------------------------------
add_custom_target(vstg_stage_editor_validate
    COMMAND "$<TARGET_FILE:vstg_stage_editor>" --validate-content
    DEPENDS vstg_stage_editor
    COMMENT "Validating the bundled demo content"
    USES_TERMINAL)

add_custom_target(vstg_stage_editor_selftest
    COMMAND "$<TARGET_FILE:vstg_stage_editor>" --self-test
    DEPENDS vstg_stage_editor
    COMMENT "Running the headless Stage Editor self-test"
    USES_TERMINAL)
