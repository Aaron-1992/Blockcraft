# Third-party code. Small single-header libraries live in third_party/; the two bigger ones are fetched at a pinned
# version so the repository stays small. Set FETCHCONTENT_SOURCE_DIR_GLFW / _MINIAUDIO to build without a network.
include(FetchContent)
set(FETCHCONTENT_QUIET ON)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

set(GLFW_BUILD_DOCS OFF CACHE INTERNAL "")
set(GLFW_BUILD_TESTS OFF CACHE INTERNAL "")
set(GLFW_BUILD_EXAMPLES OFF CACHE INTERNAL "")
set(GLFW_INSTALL OFF CACHE INTERNAL "")
FetchContent_Declare(glfw
  URL https://codeload.github.com/glfw/glfw/tar.gz/refs/tags/3.5.1
  URL_HASH SHA256=5234f4f29473e9a06bc7847d8371858dd135d38466eeeaa652fdc9f8f9ff0c20)
FetchContent_MakeAvailable(glfw)

FetchContent_Declare(miniaudio
  URL https://codeload.github.com/mackron/miniaudio/tar.gz/refs/tags/0.11.25
  URL_HASH SHA256=b900edcffe979816e2560a0580b9b1216d674b4f17fbadeca8f777a7f8ab0274
  SOURCE_SUBDIR do-not-add-its-cmake)
FetchContent_MakeAvailable(miniaudio)

add_library(bc_miniaudio STATIC third_party/miniaudio_impl.c third_party/stb_vorbis_impl.c)
target_include_directories(bc_miniaudio PUBLIC ${miniaudio_SOURCE_DIR} PRIVATE third_party)
if(UNIX AND NOT APPLE)
  target_link_libraries(bc_miniaudio PUBLIC m ${CMAKE_DL_LIBS})
endif()
