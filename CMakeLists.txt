cmake_minimum_required(VERSION 3.28)
project(PathOfTamriel VERSION 0.2.5 LANGUAGES C CXX)

option(POT_BUILD_PLUGIN "Build the SKSE plugin (needs a Windows target)" OFF)
option(POT_BUILD_TESTS "Build the rules engine's tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/dependencies.cmake)
pot_fetch_json()

# The rules engine knows nothing about Skyrim, so it also builds and runs on its own.
file(GLOB POT_CORE_SOURCES CONFIGURE_DEPENDS core/src/*.cpp)
add_library(pot_core STATIC ${POT_CORE_SOURCES})
target_include_directories(pot_core PUBLIC core/include)
target_link_libraries(pot_core PUBLIC nlohmann_json::nlohmann_json)
target_precompile_headers(pot_core PRIVATE <nlohmann/json.hpp>)
if(NOT MSVC)
	target_compile_options(pot_core PRIVATE -Wall -Wextra)
endif()

if(POT_BUILD_TESTS)
	enable_testing()
	add_executable(pot_tests tests/tests.cpp)
	target_link_libraries(pot_tests PRIVATE pot_core)
	target_compile_definitions(pot_tests PRIVATE POT_DATA="${PROJECT_SOURCE_DIR}/data/SKSE/Plugins/PathOfTamriel" POT_CORE="${PROJECT_SOURCE_DIR}/core")
	add_test(NAME rules COMMAND pot_tests)
endif()

if(POT_BUILD_PLUGIN)
	pot_fetch_commonlib()
	add_subdirectory(plugin)
endif()
