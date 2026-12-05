cmake_minimum_required(VERSION 3.20)
project(rise_native LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
include(FetchContent)

set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.4)
FetchContent_MakeAvailable(glfw)

find_package(OpenGL REQUIRED)
find_package(Freetype REQUIRED)

add_library(rise_native SHARED plot.cpp)

target_link_libraries(rise_native PRIVATE glfw OpenGL::GL Freetype::Freetype ${CMAKE_DL_LIBS})
set_target_properties(rise_native PROPERTIES PREFIX "" SUFFIX ".native" LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/..")

foreach(cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)

set_target_properties(rise_native PROPERTIES LIBRARY_OUTPUT_DIRECTORY_${cfg} "${CMAKE_CURRENT_SOURCE_DIR}/.." RUNTIME_OUTPUT_DIRECTORY_${cfg} "${CMAKE_CURRENT_SOURCE_DIR}/..")
endforeach()
