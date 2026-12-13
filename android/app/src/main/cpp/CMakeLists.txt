cmake_minimum_required(VERSION 3.22)
project(zenigh_android LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)

set(ZENIGH_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../../../..)
set(ZENIGH_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ZENIGH_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
add_subdirectory(${ZENIGH_ROOT}/engine ${CMAKE_BINARY_DIR}/engine)
# PROJECT_VERSION n'est pas defini ici : on force la version du moteur.
target_compile_definitions(zenigh_engine PUBLIC ZENIGH_VERSION="0.1.0")

add_library(zenigh_app SHARED main.cpp)
target_link_libraries(zenigh_app PRIVATE zenigh_engine android log)
# Necessaire pour que ANativeActivity_onCreate soit exporte
target_link_options(zenigh_app PRIVATE -u ANativeActivity_onCreate)
