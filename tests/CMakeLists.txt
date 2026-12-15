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
    EditorTests
    PlayerTests
)

foreach(name ${ZENIGH_TESTS})
  add_executable(${name} ${name}.cpp)
  target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(${name} PRIVATE zenigh_ai)
  add_test(NAME ${name} COMMAND ${name})
endforeach()

# L'éditeur web vit dans tools/EditorWeb : sa suite a besoin du serveur et du
# chemin de la racine statique (les fichiers HTML/CSS/JS servis au navigateur).
target_sources(EditorTests PRIVATE ${PROJECT_SOURCE_DIR}/tools/EditorWeb/EditorServer.cpp)
target_include_directories(EditorTests PRIVATE ${PROJECT_SOURCE_DIR}/tools/EditorWeb)
target_compile_definitions(EditorTests PRIVATE
    ZENIGH_EDITOR_WEBROOT="${PROJECT_SOURCE_DIR}/tools/EditorWeb/web")

# Le lecteur de jeu est dans tools/Player : sa suite teste un projet réellement
# chargé et exécuté, scripts compris.
target_sources(PlayerTests PRIVATE ${PROJECT_SOURCE_DIR}/tools/Player/PlayerCore.cpp)
target_include_directories(PlayerTests PRIVATE ${PROJECT_SOURCE_DIR}/tools/Player)
