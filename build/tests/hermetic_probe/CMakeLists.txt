cmake_minimum_required(VERSION 3.20)
project(hermetic_probe CXX)
add_executable(hermetic_probe probe.cpp)
install(TARGETS hermetic_probe RUNTIME DESTINATION bin)
