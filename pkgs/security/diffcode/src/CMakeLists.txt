cmake_minimum_required(VERSION 3.14)
project(diffcode VERSION 1.2.0)

set(CMAKE_EXPORT_COMPILE_COMMANDS 1)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/build/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/build/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/build/lib)

add_library(diffcode SHARED src/diffcode.cpp)

add_executable(endiff src/endiff.cpp)
add_executable(dediff src/dediff.cpp)

target_link_libraries(endiff diffcode)
target_link_libraries(dediff diffcode)

install(TARGETS diffcode LIBRARY)
install(TARGETS endiff RUNTIME)
install(TARGETS dediff RUNTIME)

install(FILES src/diffcode.h TYPE INCLUDE)

