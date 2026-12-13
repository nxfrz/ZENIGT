cmake_minimum_required(VERSION 3.20)
project(ZENIGH VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ZENIGH_BUILD_EDITOR "Compiler l'éditeur Qt 6 (nécessite Qt 6)" OFF)
option(ZENIGH_BUILD_TESTS  "Compiler les tests" ON)
option(ZENIGH_BUILD_TOOLS  "Compiler les outils en ligne de commande" ON)

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_subdirectory(engine)

# Module IA (sources à la racine ai/)
add_library(zenigh_ai STATIC
  ai/Assistant.cpp ai/CodeHelper.cpp ai/ProjectGenerator.cpp ai/VoiceAssistant.cpp)
target_include_directories(zenigh_ai PUBLIC ${CMAKE_SOURCE_DIR})
target_link_libraries(zenigh_ai PUBLIC zenigh_engine)

if(ZENIGH_BUILD_TOOLS)
  add_executable(zenigh_project_creator tools/ProjectCreator/main.cpp)
  target_link_libraries(zenigh_project_creator PRIVATE zenigh_ai)
endif()

if(ZENIGH_BUILD_EDITOR)
  add_subdirectory(editor)
endif()

if(ZENIGH_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
