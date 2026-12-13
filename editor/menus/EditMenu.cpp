#include "menus/EditMenu.h"
#include <QAction>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>

namespace zenigh::editor {

void EditMenu::Install(QMenuBar* bar, const EditMenuActions& actions) {
    QMenu* menu = bar->addMenu("Édition");
    auto add = [menu](const QString& text, const QKeySequence& shortcut, std::function<void()> fn) {
        QAction* action = menu->addAction(text);
        action->setShortcut(shortcut);
        QObject::connect(action, &QAction::triggered, [fn] { if (fn) fn(); });
    };
    add("Ajouter une entité", QKeySequence(Qt::CTRL | Qt::Key_N), actions.addEntity);
    add("Supprimer l'entité", QKeySequence::Delete, actions.deleteEntity);
}

} // namespace zenigh::editor
