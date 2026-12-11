cmake_minimum_required(VERSION 3.16.3)

project(PLAYER VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)

file(GLOB_RECURSE SRC_FILES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cc
)

add_executable(${PROJECT_NAME} ${SRC_FILES})

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    avformat
    avcodec
    avutil
    swresample
    swscale
    SDL2
    Threads::Threads
)

message(STATUS "========== Source Files ==========")

foreach(SRC ${SRC_FILES})
    message(STATUS "${SRC}")
endforeach()

message(STATUS "==================================")