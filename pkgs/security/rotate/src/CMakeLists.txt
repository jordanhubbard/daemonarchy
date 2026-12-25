cmake_minimum_required(VERSION 3.14)
project(rotate VERSION 1.2.0)

set(CMAKE_EXPORT_COMPILE_COMMANDS 1)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/build/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/build/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/build/lib)

add_library(rotator SHARED src/rotate_lib.cpp)

add_executable(rotate src/rotate.cpp)
add_executable(etator src/etator.cpp)

target_link_libraries(rotate rotator)
target_link_libraries(etator rotator)

install(TARGETS rotator LIBRARY)
install(TARGETS rotate RUNTIME)
install(TARGETS etator RUNTIME)
install(FILES src/rotate.h TYPE INCLUDE)

