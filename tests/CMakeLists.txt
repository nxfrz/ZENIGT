# Chaque suite est un exécutable autonome ; `ctest` les exécute toutes.
set(ZENIGH_TESTS
    CoreTests
    MathTests
    SceneTests
    AssetTests
    RendererTests
    PhysicsTests
    RenderTests
    ScriptTests
    RuntimeTests
    PerfTests
)

foreach(name ${ZENIGH_TESTS})
  add_executable(${name} ${name}.cpp)
  target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(${name} PRIVATE zenigh_ai)
  add_test(NAME ${name} COMMAND ${name})
endforeach()
