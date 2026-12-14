file(GLOB_RECURSE ZENIGH_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

find_package(Threads REQUIRED)
add_library(zenigh_engine STATIC ${ZENIGH_ENGINE_SOURCES})
target_include_directories(zenigh_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(zenigh_engine PUBLIC ZENIGH_VERSION="${PROJECT_VERSION}")
target_link_libraries(zenigh_engine PUBLIC Threads::Threads)
if(WIN32)
  # Winsock pour le serveur HTTP de l'éditeur web (engine/networking).
  target_link_libraries(zenigh_engine PUBLIC ws2_32)
endif()
