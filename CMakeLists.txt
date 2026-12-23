cmake_minimum_required(VERSION 3.21)
project(Blockcraft VERSION 7.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(BC_BUILD_TESTS "Build the unit tests" ON)
option(BC_NATIVE "Optimise for this machine's CPU" OFF)

include(cmake/Dependencies.cmake)
find_package(Threads REQUIRED)

# --- Everything without a window or a GPU: shared by the game, the tools and the tests ------------------------------
file(GLOB BC_CORE_SOURCES CONFIGURE_DEPENDS
  src/core/*.cpp src/world/*.cpp src/worldgen/*.cpp src/game/*.cpp)
add_library(bc_core STATIC ${BC_CORE_SOURCES})
target_include_directories(bc_core PUBLIC src third_party)
target_compile_definitions(bc_core PUBLIC BC_VERSION="${PROJECT_VERSION}")
execute_process(COMMAND git -C ${CMAKE_CURRENT_SOURCE_DIR} describe --always --dirty --match no-tag
  OUTPUT_VARIABLE BC_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
set_source_files_properties(src/core/log.cpp PROPERTIES COMPILE_DEFINITIONS BC_COMMIT="${BC_COMMIT}")
target_link_libraries(bc_core PUBLIC Threads::Threads)

if(MSVC)
  target_compile_options(bc_core PUBLIC /W3 /permissive- /Zc:preprocessor /utf-8)
  target_compile_definitions(bc_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(bc_core PUBLIC -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
    $<$<CXX_COMPILER_ID:GNU>:-Wno-restrict>   # a false alarm of GCC 12 on "text" + std::string
    $<$<CONFIG:Release>:-O3> -fno-math-errno -fno-trapping-math)
  if(BC_NATIVE)
    target_compile_options(bc_core PUBLIC -march=native)
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
    target_compile_options(bc_core PUBLIC $<IF:$<BOOL:${BC_ZIG}>,-mcpu=x86_64_v2,-march=x86-64-v2>)
  endif()
endif()

# --- The game -------------------------------------------------------------------------------------------------------
file(GLOB BC_GAME_SOURCES CONFIGURE_DEPENDS
  src/platform/*.cpp src/render/*.cpp src/ui/*.cpp src/audio/*.cpp)
add_executable(blockcraft src/main.cpp ${BC_GAME_SOURCES})
target_link_libraries(blockcraft PRIVATE bc_core bc_miniaudio glfw)
if(WIN32)
  set_target_properties(blockcraft PROPERTIES OUTPUT_NAME Blockcraft)
  configure_file(cmake/windows/blockcraft.rc.in blockcraft.rc @ONLY)   # icon, version, UTF-8 and sharp text
  enable_language(RC)
  target_sources(blockcraft PRIVATE ${CMAKE_BINARY_DIR}/blockcraft.rc)
  if(NOT MSVC)
    target_link_options(blockcraft PRIVATE -static -Wl,--subsystem,windows)   # no console window behind the game
  else()
    set_target_properties(blockcraft PROPERTIES WIN32_EXECUTABLE ON)
    target_link_options(blockcraft PRIVATE /ENTRY:mainCRTStartup)
  endif()
endif()

# The game looks for `assets/` next to the executable first, then in the source tree (developer builds).
target_compile_definitions(blockcraft PRIVATE BC_SOURCE_ASSETS="${CMAKE_SOURCE_DIR}/assets" GLFW_INCLUDE_NONE)

# --- Tools and tests ------------------------------------------------------------------------------------------------
add_executable(worldmap tools/worldmap.cpp)
target_link_libraries(worldmap PRIVATE bc_core)

if(BC_BUILD_TESTS)
  enable_testing()
  file(GLOB BC_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
  add_executable(bc_tests ${BC_TEST_SOURCES})
  target_link_libraries(bc_tests PRIVATE bc_core)
  add_test(NAME bc_tests COMMAND bc_tests)
endif()
