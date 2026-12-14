cmake_minimum_required(VERSION 3.24)
project(Hearthquill VERSION 0.7.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- CommonLibSSE-NG (git submodule: alandtse/CommonLibSSE-NG, the same commit as Hearthedging): one DLL for SE 1.5.97,
# AE and 1.7.x
set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(extern/CommonLibSSE-NG EXCLUDE_FROM_ALL)
include(extern/CommonLibSSE-NG/cmake/CommonLibSSE.cmake)

find_package(minhook CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)

add_commonlibsse_plugin(${PROJECT_NAME}
    AUTHOR "evodube"
    USE_ADDRESS_LIBRARY
    SOURCES src/main.cpp src/Tr.cpp src/SmfPage.cpp src/WebMenu.cpp src/GameCursor.cpp src/TypeFace.cpp src/Hub.cpp src/Rules.cpp src/State.cpp src/BookPool.cpp src/BookText.cpp src/Serialization.cpp
            src/Sync.cpp src/Game.cpp src/PressRig.cpp src/Overlay.cpp src/Menu.cpp src/Book.cpp src/Editor.cpp src/Reader.cpp src/Print.cpp src/Audio.cpp
            src/lab/Scene.cpp src/lab/Render3D.cpp)

target_include_directories(${PROJECT_NAME} PRIVATE src extern/SKSEMenuFramework extern/hearthhub)   # (not src/lab: a name there would shadow a system header on Windows)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)
target_compile_definitions(${PROJECT_NAME} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
# (after add_commonlibsse_plugin: FindZLIB's regexes leave CMAKE_MATCH_* behind for CommonLib's version parsing)
find_package(ZLIB REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE minhook::minhook nlohmann_json::nlohmann_json imgui::imgui ZLIB::ZLIB d3d11 dxgi d3dcompiler windowscodecs ole32)

if (MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8 /permissive- /Zc:preprocessor)
    target_link_options(${PROJECT_NAME} PRIVATE "$<$<CONFIG:Release>:/DEBUG:FULL;/OPT:REF;/OPT:ICF>")
endif()
