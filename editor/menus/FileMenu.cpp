#include "menus/FileMenu.h"
#include <QAction>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>

namespace zenigh::editor {

void FileMenu::Install(QMenuBar* bar, const FileMenuActions& actions) {
    QMenu* menu = bar->addMenu("Fichier");
    auto add = [menu](const QString& text, const QKeySequence& shortcut, std::function<void()> fn) {
        QAction* action = menu->addAction(text);
        action->setShortcut(shortcut);
        QObject::connect(action, &QAction::triggered, [fn] { if (fn) fn(); });
    };
    add("Nouvelle scène", QKeySequence::New, actions.newScene);
    add("Ouvrir une scène…", QKeySequence::Open, actions.openScene);
    add("Enregistrer la scène…", QKeySequence::Save, actions.saveScene);
    add("Quitter", QKeySequence::Quit, actions.quit);
}

} // namespace zenigh::editor
