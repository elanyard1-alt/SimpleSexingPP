cmake_minimum_required(VERSION 3.24)

set(PROJECT_NAME "SimpleSexingPP")
set(PROJECT_VERSION_MAJOR 1)
set(PROJECT_VERSION_MINOR 1)
set(PROJECT_VERSION_PATCH 0)
set(PROJECT_VERSION_TWEAK 0)
set(PROJECT_AUTHOR "SimpleSexingPP Contributors")

project(
    ${PROJECT_NAME}
    VERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}.${PROJECT_VERSION_TWEAK}
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)

if(MSVC)
    file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}" _NATIVE_SRC_DIR)
    add_compile_options(
        /utf-8
        /permissive-
        /Zc:preprocessor
        /EHsc
        /MP
        "/d1trimfile:${_NATIVE_SRC_DIR}\\"
        "/d1trimfile:${CMAKE_SOURCE_DIR}/"
    )
    add_link_options(
        "/PDBALTPATH:%_PDB%"
    )
    add_compile_definitions(
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        UNICODE
        _UNICODE
    )
endif()

include(FetchContent)

# Self-contained dependencies via FetchContent so anyone can build out of the box.
set(FMT_INSTALL OFF CACHE BOOL "" FORCE)
set(FMT_TEST OFF CACHE BOOL "" FORCE)
set(FMT_DOC OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    fmt
    GIT_REPOSITORY https://github.com/fmtlib/fmt.git
    GIT_TAG 11.1.4
    GIT_SHALLOW TRUE
)

set(SPDLOG_FMT_EXTERNAL ON CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SPDLOG_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG v1.15.1
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    rapidcsv
    GIT_REPOSITORY https://github.com/d99kris/rapidcsv.git
    GIT_TAG v8.84
    GIT_SHALLOW TRUE
)

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(fmt spdlog rapidcsv nlohmann_json)

# Expose rapidcsv and spdlog for CommonLibSSE-NG's CMakeLists.txt
set(RAPIDCSV_INCLUDE_DIRS "${rapidcsv_SOURCE_DIR}/src" CACHE PATH "" FORCE)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# Create a tiny Findspdlog shim in build dir so find_package(spdlog CONFIG REQUIRED) works without vcpkg
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cmake-shims/spdlog")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/cmake-shims/spdlog/spdlogConfig.cmake" "# Shim for FetchContent spdlog\n")
set(spdlog_DIR "${CMAKE_CURRENT_BINARY_DIR}/cmake-shims/spdlog" CACHE PATH "" FORCE)

# Skip CommonLibSSE install export rules (not needed when building a plugin DLL)
set(CMAKE_SKIP_INSTALL_RULES ON)

set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR ON CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SKSE_SUPPORT_XBYAK OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    CommonLibSSE
    GIT_REPOSITORY https://github.com/QTR-Modding/CommonLibSSE-NG.git
    GIT_TAG 7d97ad2a
)
FetchContent_MakeAvailable(CommonLibSSE)

# Version resource
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/version.rc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/version.rc"
    @ONLY
)

set(PLUGIN_HEADERS
    src/PCH.h
    src/Config.h
    src/Localization.h
    src/KeyNames.h
    src/ActorQueue.h
    src/SexLabBridge.h
    src/UI.h
)

set(PLUGIN_SOURCES
    src/main.cpp
    src/Config.cpp
    src/Localization.cpp
    src/ActorQueue.cpp
    src/SexLabBridge.cpp
    src/UI.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/version.rc"
)

include("${CommonLibSSE_SOURCE_DIR}/cmake/CommonLibSSE.cmake")

add_commonlibsse_plugin(
    ${PROJECT_NAME}
    AUTHOR "${PROJECT_AUTHOR}"
    SOURCES ${PLUGIN_HEADERS} ${PLUGIN_SOURCES}
)

target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)

target_include_directories(
    ${PROJECT_NAME}
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/extern"
)

target_link_libraries(
    ${PROJECT_NAME}
    PRIVATE
        nlohmann_json::nlohmann_json
        spdlog::spdlog
)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W4 /wd4100 /wd4201)
endif()
