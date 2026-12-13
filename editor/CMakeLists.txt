find_package(Qt6 REQUIRED COMPONENTS Widgets)
set(CMAKE_AUTOMOC ON)

add_executable(zenigh_editor
  main.cpp MainWindow.cpp
  panels/HierarchyPanel.cpp panels/InspectorPanel.cpp
  panels/AssetBrowserPanel.cpp panels/ConsolePanel.cpp
  viewport/Viewport.cpp viewport/CameraController.cpp
  menus/FileMenu.cpp menus/EditMenu.cpp menus/ViewMenu.cpp)

target_include_directories(zenigh_editor PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(zenigh_editor PRIVATE zenigh_engine Qt6::Widgets)

if(WIN32)
  set_target_properties(zenigh_editor PROPERTIES WIN32_EXECUTABLE ON)
endif()

# Copie le thème à côté de l'exécutable
add_custom_command(TARGET zenigh_editor POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:zenigh_editor>/themes
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_CURRENT_SOURCE_DIR}/themes/DarkTheme.qss
          $<TARGET_FILE_DIR:zenigh_editor>/themes/DarkTheme.qss)
