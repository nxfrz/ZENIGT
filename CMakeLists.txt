cmake_minimum_required(VERSION 3.20)
project(ZENIGH VERSION 0.4.1 LANGUAGES CXX)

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

  # Éditeur web : serveur HTTP + interface HTML/CSS/JS, sans dépendance à Qt.
  add_executable(zenigh_editor_web tools/EditorWeb/main.cpp tools/EditorWeb/EditorServer.cpp)
  target_include_directories(zenigh_editor_web PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tools/EditorWeb)
  target_compile_definitions(zenigh_editor_web PRIVATE
      ZENIGH_EDITOR_WEBROOT="${CMAKE_CURRENT_SOURCE_DIR}/tools/EditorWeb/web"
      # Version unique : celle de l'application installée, pas un numéro à part.
      ZENIGH_VERSION="${PROJECT_VERSION}")
  target_link_libraries(zenigh_editor_web PRIVATE zenigh_ai)
  # L'interface est cherchée à côté du binaire : on la copie après le build pour
  # que l'exécutable soit utilisable hors de l'arborescence des sources.
  add_custom_command(TARGET zenigh_editor_web POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/EditorWeb/web
            $<TARGET_FILE_DIR:zenigh_editor_web>/web)

  # Lecteur de jeu : exécutable autonome qui ouvre un projet et le fait tourner.
  # Sur Windows c'est une vraie fenêtre ; ailleurs il tourne en mode sans écran
  # (utilisé par les tests).
  if(WIN32)
    add_executable(zenigh_player WIN32 tools/Player/main.cpp tools/Player/PlayerCore.cpp)
    if(MSVC)
      target_link_options(zenigh_player PRIVATE /ENTRY:wWinMainCRTStartup)
    else()
      target_link_options(zenigh_player PRIVATE -municode -mwindows -static)
    endif()
  else()
    add_executable(zenigh_player tools/Player/main.cpp tools/Player/PlayerCore.cpp)
  endif()
  target_include_directories(zenigh_player PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tools/Player)
  target_compile_definitions(zenigh_player PRIVATE ZENIGH_VERSION="${PROJECT_VERSION}")
  target_link_libraries(zenigh_player PRIVATE zenigh_ai)
endif()

if(WIN32 AND ZENIGH_BUILD_TOOLS)
  add_executable(zenigh_hub WIN32 tools/Hub/main.cpp tools/Hub/hub.rc)
  target_link_libraries(zenigh_hub PRIVATE zenigh_ai shell32 ole32 user32 gdi32)
  if(MSVC)
    target_link_options(zenigh_hub PRIVATE /ENTRY:wWinMainCRTStartup)
  else()
    target_link_options(zenigh_hub PRIVATE -municode -mwindows -static)
  endif()
  # Le Hub lance l'éditeur : le serveur doit être livré à côté de lui.
  add_custom_command(TARGET zenigh_hub POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:zenigh_editor_web> $<TARGET_FILE_DIR:zenigh_hub>)
endif()

if(ZENIGH_BUILD_EDITOR)
  add_subdirectory(editor)
endif()

if(ZENIGH_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# ---------------------------------------------------------------------------
# Installation et paquets (.deb sous Linux, .exe NSIS sous Windows)
# ---------------------------------------------------------------------------
include(GNUInstallDirs)

install(TARGETS zenigh_engine zenigh_ai
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}/zenigh COMPONENT sdk)
install(DIRECTORY engine/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/zenigh COMPONENT sdk
        FILES_MATCHING PATTERN "*.h")
install(DIRECTORY ai/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/zenigh/ai COMPONENT sdk
        FILES_MATCHING PATTERN "*.h")
install(DIRECTORY shaders projects docs
        DESTINATION ${CMAKE_INSTALL_DATADIR}/zenigh COMPONENT runtime)
install(FILES README.md LICENSE
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/zenigh COMPONENT runtime)
if(TARGET zenigh_hub)
  install(TARGETS zenigh_hub RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT runtime)
endif()
if(ZENIGH_BUILD_TOOLS)
  install(TARGETS zenigh_project_creator RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT runtime)
  # L'éditeur et son interface : sans eux, le Hub n'a rien à ouvrir.
  install(TARGETS zenigh_editor_web zenigh_player
          RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT runtime)
  # Le slash final est indispensable : sans lui, CMake recrée un sous-dossier
  # « web » et l'interface finit dans bin/web/web.
  install(DIRECTORY tools/EditorWeb/web/
          DESTINATION ${CMAKE_INSTALL_BINDIR}/web COMPONENT runtime)
endif()

set(CPACK_PACKAGE_NAME "zenigh-engine")
set(CPACK_PACKAGE_VENDOR "ZENIGH")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "ZENIGH ENGINE - moteur de jeux video independant")
set(CPACK_PACKAGE_CONTACT "nxfrz")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_COMPONENTS_ALL runtime sdk)
if(WIN32)
  set(CPACK_GENERATOR "NSIS;ZIP")
  set(CPACK_PACKAGE_INSTALL_DIRECTORY "ZENIGH ENGINE")
  set(CPACK_NSIS_MODIFY_PATH ON)
  # Logo, raccourcis Menu Démarrer + Bureau, lancement du Hub
  set(CPACK_NSIS_MUI_ICON   "${CMAKE_SOURCE_DIR}/branding/zenigh.ico")
  set(CPACK_NSIS_MUI_UNIICON "${CMAKE_SOURCE_DIR}/branding/zenigh.ico")
  set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\zenigh_hub.exe")
  set(CPACK_NSIS_DISPLAY_NAME "ZENIGH ENGINE")
  set(CPACK_NSIS_PACKAGE_NAME "ZENIGH ENGINE")
  set(CPACK_PACKAGE_EXECUTABLES "zenigh_hub" "ZENIGH ENGINE")
  set(CPACK_CREATE_DESKTOP_LINKS "zenigh_hub")
  set(CPACK_NSIS_MUI_FINISHPAGE_RUN "zenigh_hub.exe")
  set(CPACK_NSIS_URL_INFO_ABOUT "https://github.com/nxfrz/ZENIGT")
else()
  set(CPACK_GENERATOR "DEB;TGZ")
  set(CPACK_DEBIAN_PACKAGE_SECTION "devel")
  set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
  set(CPACK_DEB_COMPONENT_INSTALL OFF)
  set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
endif()
include(CPack)
