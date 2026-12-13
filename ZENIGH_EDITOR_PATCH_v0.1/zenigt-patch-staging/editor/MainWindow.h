#pragma once

#include <QMainWindow>
#include <QString>
#include <QVector>
#include "scene/Scene.h"

class QAction;
class QDockWidget;
class QToolBar;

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
    void ShowSettings();
    void ApplyEditorLevel(const QString& level);
    void SetWorkspaceMode(const QString& mode);
    void SetPlayState(const QString& state);

    Scene scene_;
    int counter_ = 0;
    QString editorLevel_ = "facile";
    QString workspaceMode_ = "3D";
    QString playState_ = "STOP";
    HierarchyPanel* hierarchy_ = nullptr;
    InspectorPanel* inspector_ = nullptr;
    AssetBrowserPanel* assets_ = nullptr;
    ConsolePanel* console_ = nullptr;
    Viewport* viewport_ = nullptr;
    QVector<QDockWidget*> docks_;
    QVector<QAction*> advancedActions_;
    QToolBar* mainToolbar_ = nullptr;
};

} // namespace zenigh::editor
