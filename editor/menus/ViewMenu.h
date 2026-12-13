#pragma once
#include <vector>

class QDockWidget;
class QMenuBar;

namespace zenigh::editor {

class ViewMenu {
public:
    // Ajoute un menu « Affichage » avec une case à cocher par panneau.
    static void Install(QMenuBar* bar, const std::vector<QDockWidget*>& docks);
};

} // namespace zenigh::editor
