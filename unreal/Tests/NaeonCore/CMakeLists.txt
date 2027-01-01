# Builds the engine-independent core without Unreal, so that CI and any laptop can run its tests.
#   cmake -S unreal/Tests/NaeonCore -B build && cmake --build build --config Release && ctest --test-dir build -C Release --output-on-failure
cmake_minimum_required(VERSION 3.20)
project(NaeonCoreTests CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release)
endif()

set(CORE ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/NaeonCore)
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS ${CORE}/Private/*.cpp)
list(FILTER CORE_SOURCES EXCLUDE REGEX "NaeonCoreModule\\.cpp$")
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

add_executable(naeon-core-tests ${CORE_SOURCES} ${TEST_SOURCES})
target_include_directories(naeon-core-tests PRIVATE ${CORE}/Public ${CORE}/Private)
target_compile_features(naeon-core-tests PRIVATE cxx_std_20)
target_compile_definitions(naeon-core-tests PRIVATE NAEON_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Content/Data")

# The engine builds modules without exceptions and RTTI and treats shadowing as an error.
if(MSVC)
	# The editor loads the core as a DLL, and exporting a class compiles every implicit member of it.
	target_compile_definitions(naeon-core-tests PRIVATE "NAEONCORE_API=__declspec(dllexport)")
	target_compile_options(naeon-core-tests PRIVATE /W4 /WX /wd4251 /permissive- /utf-8 /fp:precise)
else()
	target_compile_definitions(naeon-core-tests PRIVATE NAEONCORE_API=)
	target_compile_options(naeon-core-tests PRIVATE -Wall -Wextra -Wshadow -Wconversion -Werror -fno-exceptions -fno-rtti -ffp-contract=off)
endif()

enable_testing()
add_test(NAME naeon-core COMMAND naeon-core-tests)
