#include "MainWindow.h"
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QMenuBar>
#include <QMessageBox>
#include <vector>
#include "menus/EditMenu.h"
#include "menus/FileMenu.h"
#include "menus/ViewMenu.h"
#include "panels/AssetBrowserPanel.h"
#include "panels/ConsolePanel.h"
#include "panels/HierarchyPanel.h"
#include "panels/InspectorPanel.h"
#include "viewport/Viewport.h"

namespace zenigh::editor {

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), scene_("Nouvelle scène") {
    setWindowTitle("ZENIGH Editor");

    viewport_ = new Viewport(this);
    setCentralWidget(viewport_);

    hierarchy_ = new HierarchyPanel(this);
    hierarchy_->SetScene(&scene_);
    inspector_ = new InspectorPanel(this);
    assets_ = new AssetBrowserPanel(this);
    assets_->SetRoot(QDir::currentPath());
    console_ = new ConsolePanel(this);

    std::vector<QDockWidget*> docks;
    auto addDock = [&](const QString& title, QWidget* widget, Qt::DockWidgetArea area) {
        auto* dock = new QDockWidget(title, this);
        dock->setWidget(widget);
        addDockWidget(area, dock);
        docks.push_back(dock);
        return dock;
    };
    addDock("Hiérarchie", hierarchy_, Qt::LeftDockWidgetArea);
    addDock("Inspecteur", inspector_, Qt::RightDockWidgetArea);
    QDockWidget* assetDock = addDock("Assets", assets_, Qt::BottomDockWidgetArea);
    QDockWidget* consoleDock = addDock("Console", console_, Qt::BottomDockWidgetArea);
    tabifyDockWidget(assetDock, consoleDock);
    assetDock->raise();

    FileMenu::Install(menuBar(), {[this] { NewScene(); }, [this] { OpenScene(); },
                                  [this] { SaveScene(); }, [this] { close(); }});
    EditMenu::Install(menuBar(), {[this] { AddEntity(); }, [this] { DeleteSelected(); }});
    ViewMenu::Install(menuBar(), docks);

    hierarchy_->onSelectionChanged = [this] { OnSelectionChanged(); };
    inspector_->onNameChanged = [this] { hierarchy_->Refresh(); };
    RefreshAll();
}

MainWindow::~MainWindow() = default;

void MainWindow::RefreshAll() {
    hierarchy_->Refresh();
    OnSelectionChanged();
}

void MainWindow::OnSelectionChanged() {
    inspector_->SetTarget(&scene_, hierarchy_->SelectedEntity());
}

void MainWindow::NewScene() {
    scene_.Clear();
    scene_.SetName("Nouvelle scène");
    counter_ = 0;
    RefreshAll();
}

void MainWindow::OpenScene() {
    const QString path = QFileDialog::getOpenFileName(this, "Ouvrir une scène", QString(),
                                                      "Scènes ZENIGH (*.zscene)");
    if (path.isEmpty()) return;
    if (!scene_.Load(path.toStdString()))
        QMessageBox::warning(this, "ZENIGH", "Impossible de charger cette scène.");
    RefreshAll();
}

void MainWindow::SaveScene() {
    const QString path = QFileDialog::getSaveFileName(this, "Enregistrer la scène", QString(),
                                                      "Scènes ZENIGH (*.zscene)");
    if (path.isEmpty()) return;
    if (!scene_.Save(path.toStdString()))
        QMessageBox::warning(this, "ZENIGH", "Impossible d'enregistrer la scène.");
}

void MainWindow::AddEntity() {
    scene_.CreateEntity("Entité " + std::to_string(++counter_));
    RefreshAll();
}

void MainWindow::DeleteSelected() {
    const EntityId id = hierarchy_->SelectedEntity();
    if (!id.IsNull()) scene_.DestroyEntity(id);
    RefreshAll();
}

} // namespace zenigh::editor
