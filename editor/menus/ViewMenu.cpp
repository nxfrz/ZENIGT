#include "menus/ViewMenu.h"
#include <QDockWidget>
#include <QMenu>
#include <QMenuBar>

namespace zenigh::editor {

void ViewMenu::Install(QMenuBar* bar, const std::vector<QDockWidget*>& docks) {
    QMenu* menu = bar->addMenu("Affichage");
    for (QDockWidget* dock : docks) menu->addAction(dock->toggleViewAction());
}

} // namespace zenigh::editor
