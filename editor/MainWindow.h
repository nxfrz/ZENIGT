#pragma once
#include <QMainWindow>
#include "scene/Scene.h"

namespace zenigh::editor {

class HierarchyPanel;
class InspectorPanel;
class AssetBrowserPanel;
class ConsolePanel;
class Viewport;

class MainWindow : public QMainWindow {
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

private:
    void NewScene();
    void OpenScene();
    void SaveScene();
    void AddEntity();
    void DeleteSelected();
    void RefreshAll();
    void OnSelectionChanged();

    Scene scene_;
    int counter_ = 0;
    HierarchyPanel* hierarchy_ = nullptr;
    InspectorPanel* inspector_ = nullptr;
    AssetBrowserPanel* assets_ = nullptr;
    ConsolePanel* console_ = nullptr;
    Viewport* viewport_ = nullptr;
};

} // namespace zenigh::editor
