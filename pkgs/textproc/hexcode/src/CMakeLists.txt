cmake_minimum_required(VERSION 3.14)
project(hexcode VERSION 1.0.0)

set(CMAKE_EXPORT_COMPILE_COMMANDS 1)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/build/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/build/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/build/lib)

add_library(hexcode SHARED src/hexcode.cpp)

add_executable(enhex src/enhex.cpp)
add_executable(dehex src/dehex.cpp)

target_link_libraries(enhex hexcode)
target_link_libraries(dehex hexcode)

install(TARGETS hexcode LIBRARY)
install(TARGETS enhex RUNTIME)
install(TARGETS dehex RUNTIME)
install(FILES src/hexcode.h TYPE INCLUDE)

