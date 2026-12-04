cmake_minimum_required(VERSION 3.21)
project(Hearthquill VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(CommonLibSSE CONFIG REQUIRED)
find_package(minhook CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

add_commonlibsse_plugin(${PROJECT_NAME}
	AUTHOR "Dan"
	SOURCES
		src/main.cpp src/Rules.cpp src/State.cpp src/BookPool.cpp src/BookText.cpp src/Serialization.cpp
		src/Bridge.cpp src/Game.cpp src/PressRig.cpp src/Ui.cpp)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)
target_link_libraries(${PROJECT_NAME} PRIVATE minhook::minhook nlohmann_json::nlohmann_json)
target_compile_options(${PROJECT_NAME} PRIVATE /W4 /permissive- /utf-8)
