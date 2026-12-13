#include "MainWindow.h"

#include <QAction>
#include <QDialog>
#include <QKeySequence>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWidget>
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
namespace {

QString LevelLabel(const QString& level) {
    if (level == "moyen") return "MOYEN";
    if (level == "difficile") return "DIFFICILE";
    return "FACILE";
}

QPushButton* MakeLevelButton(const QString& title, const QString& subtitle,
                             const QString& level, const QString& selected) {
    auto* button = new QPushButton(title + "\n" + subtitle);
    button->setCheckable(true);
    button->setChecked(level == selected);
    button->setMinimumHeight(76);
    button->setProperty("editorLevel", level);
    button->setObjectName("levelChoice");
    return button;
}

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), scene_("Nouvelle scène") {
    setWindowTitle("ZENIGH ENGINE — Éditeur");
    setMinimumSize(1080, 680);
    QSettings settings("ZENIGH", "ZENIGH ENGINE");
    editorLevel_ = settings.value("editor/level", "facile").toString();

    viewport_ = new Viewport(this);
    setCentralWidget(viewport_);

    hierarchy_ = new HierarchyPanel(this);
    hierarchy_->SetScene(&scene_);
    inspector_ = new InspectorPanel(this);
    assets_ = new AssetBrowserPanel(this);
    assets_->SetRoot(QDir::currentPath());
    console_ = new ConsolePanel(this);

    auto addDock = [this](const QString& title, QWidget* widget, Qt::DockWidgetArea area) {
        auto* dock = new QDockWidget(title, this);
        dock->setObjectName(title);
        dock->setWidget(widget);
        dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
        addDockWidget(area, dock);
        docks_.push_back(dock);
        return dock;
    };
    addDock("HIÉRARCHIE", hierarchy_, Qt::LeftDockWidgetArea);
    addDock("INSPECTEUR", inspector_, Qt::RightDockWidgetArea);
    QDockWidget* assetDock = addDock("CONTENU", assets_, Qt::BottomDockWidgetArea);
    QDockWidget* consoleDock = addDock("CONSOLE", console_, Qt::BottomDockWidgetArea);
    tabifyDockWidget(assetDock, consoleDock);
    assetDock->raise();

    FileMenu::Install(menuBar(), {[this] { NewScene(); }, [this] { OpenScene(); },
                                  [this] { SaveScene(); }, [this] { close(); }});
    EditMenu::Install(menuBar(), {[this] { AddEntity(); }, [this] { DeleteSelected(); }});
    const std::vector<QDockWidget*> dockList(docks_.begin(), docks_.end());
    ViewMenu::Install(menuBar(), dockList);

    QMenu* projectMenu = menuBar()->addMenu("Projet");
    QAction* settingsAction = projectMenu->addAction("Paramètres de l'éditeur…");
    settingsAction->setShortcut(QKeySequence("Ctrl+,"));
    connect(settingsAction, &QAction::triggered, this, [this] { ShowSettings(); });
    QAction* projectInfo = projectMenu->addAction("À propos de ZENIGH ENGINE");
    connect(projectInfo, &QAction::triggered, this, [this] {
        QMessageBox::information(this, "ZENIGH ENGINE",
            "ZENIGH ENGINE 0.1\nÉditeur de jeux 2D, 3D et VR en développement.\n"
            "Les aperçus 2D/3D/VR ne remplacent pas encore les moteurs de rendu finaux.");
    });

    mainToolbar_ = addToolBar("Outils principaux");
    mainToolbar_->setObjectName("MainToolbar");
    mainToolbar_->setMovable(false);
    mainToolbar_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    mainToolbar_->addAction("＋ Entité", this, [this] { AddEntity(); });
    mainToolbar_->addSeparator();
    mainToolbar_->addAction("▶ Play", this, [this] { SetPlayState("PLAY"); });
    mainToolbar_->addAction("Ⅱ Pause", this, [this] { SetPlayState("PAUSE"); });
    mainToolbar_->addAction("■ Stop", this, [this] { SetPlayState("STOP"); });
    mainToolbar_->addSeparator();
    auto* modeLabel = new QLabel("  VUE  ", this);
    mainToolbar_->addWidget(modeLabel);
    auto* modeCombo = new QComboBox(this);
    modeCombo->addItems({"2D", "3D", "VR"});
    modeCombo->setCurrentText(workspaceMode_);
    modeCombo->setMinimumWidth(90);
    mainToolbar_->addWidget(modeCombo);
    connect(modeCombo, &QComboBox::currentTextChanged, this, [this](const QString& mode) {
        SetWorkspaceMode(mode);
    });
    mainToolbar_->addSeparator();
    QAction* settingsToolbar = mainToolbar_->addAction("⚙ Paramètres");
    connect(settingsToolbar, &QAction::triggered, this, [this] { ShowSettings(); });

    hierarchy_->onSelectionChanged = [this] { OnSelectionChanged(); };
    inspector_->onNameChanged = [this] { hierarchy_->Refresh(); };
    statusBar()->showMessage("Prêt  •  Mode FACILE  •  Projet local");
    ApplyEditorLevel(editorLevel_);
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
    statusBar()->showMessage("Nouvelle scène créée", 3000);
}

void MainWindow::OpenScene() {
    const QString path = QFileDialog::getOpenFileName(this, "Ouvrir une scène", QString(),
                                                      "Scènes ZENIGH (*.zscene)");
    if (path.isEmpty()) return;
    if (!scene_.Load(path.toStdString()))
        QMessageBox::warning(this, "ZENIGH", "Impossible de charger cette scène.");
    else
        statusBar()->showMessage("Scène chargée : " + path, 5000);
    RefreshAll();
}

void MainWindow::SaveScene() {
    const QString path = QFileDialog::getSaveFileName(this, "Enregistrer la scène", QString(),
                                                      "Scènes ZENIGH (*.zscene)");
    if (path.isEmpty()) return;
    if (!scene_.Save(path.toStdString()))
        QMessageBox::warning(this, "ZENIGH", "Impossible d'enregistrer cette scène.");
    else
        statusBar()->showMessage("Scène enregistrée : " + path, 5000);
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

void MainWindow::ShowSettings() {
    QDialog dialog(this);
    dialog.setWindowTitle("Paramètres de ZENIGH ENGINE");
    dialog.setMinimumWidth(480);
    auto* layout = new QVBoxLayout(&dialog);
    auto* heading = new QLabel("NIVEAU DE L'ÉDITEUR", &dialog);
    heading->setObjectName("settingsHeading");
    layout->addWidget(heading);
    auto* description = new QLabel(
        "Choisis la quantité d'outils affichés. Tu peux changer de niveau à tout moment.", &dialog);
    description->setWordWrap(true);
    description->setObjectName("mutedText");
    layout->addWidget(description);

    auto* easy = MakeLevelButton("FACILE", "Découverte • outils essentiels", "facile", editorLevel_);
    auto* medium = MakeLevelButton("MOYEN", "Création • outils avancés", "moyen", editorLevel_);
    auto* hard = MakeLevelButton("DIFFICILE", "Expert • espace de travail complet", "difficile", editorLevel_);
    layout->addWidget(easy);
    layout->addWidget(medium);
    layout->addWidget(hard);
    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    auto* closeButton = new QPushButton("Fermer", &dialog);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    const auto choose = [&dialog, this](QPushButton* button) {
        ApplyEditorLevel(button->property("editorLevel").toString());
        dialog.accept();
    };
    connect(easy, &QPushButton::clicked, &dialog, [=] { choose(easy); });
    connect(medium, &QPushButton::clicked, &dialog, [=] { choose(medium); });
    connect(hard, &QPushButton::clicked, &dialog, [=] { choose(hard); });
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void MainWindow::ApplyEditorLevel(const QString& level) {
    editorLevel_ = level;
    QSettings settings("ZENIGH", "ZENIGH ENGINE");
    settings.setValue("editor/level", editorLevel_);

    const bool showAdvanced = editorLevel_ != "facile";
    const bool showExpert = editorLevel_ == "difficile";
    for (QAction* action : advancedActions_) action->setVisible(showAdvanced);
    if (inspector_) inspector_->setVisible(true);
    if (hierarchy_) hierarchy_->setVisible(true);
    if (assets_) assets_->setVisible(true);
    if (console_) console_->setVisible(showAdvanced);
    if (mainToolbar_) mainToolbar_->setVisible(true);

    // Les panneaux restent dockables dans tous les modes ; le mode facile masque
    // uniquement les panneaux de diagnostic, le mode expert les réaffiche.
    for (QDockWidget* dock : docks_) {
        if (dock->windowTitle() == "CONSOLE") dock->setVisible(showAdvanced);
        if (dock->windowTitle() == "CONTENU") dock->setVisible(true);
    }
    if (showExpert) {
        for (QDockWidget* dock : docks_) dock->setFeatures(
            QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
    } else {
        for (QDockWidget* dock : docks_) dock->setFeatures(
            QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    }
    statusBar()->showMessage("Niveau de l'éditeur : " + LevelLabel(editorLevel_), 4000);
}

void MainWindow::SetWorkspaceMode(const QString& mode) {
    workspaceMode_ = mode;
    viewport_->SetViewMode(mode);
    statusBar()->showMessage("Espace de travail " + mode + " — aperçu éditeur", 4000);
}

void MainWindow::SetPlayState(const QString& state) {
    playState_ = state;
    if (state == "PLAY") statusBar()->showMessage("APERÇU : lecture demandée (simulation complète en développement)", 4000);
    else if (state == "PAUSE") statusBar()->showMessage("APERÇU : pause (simulation complète en développement)", 4000);
    else statusBar()->showMessage("APERÇU : arrêté", 3000);
}

} // namespace zenigh::editor
