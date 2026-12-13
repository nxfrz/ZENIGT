#pragma once
#include <functional>

class QMenuBar;

namespace zenigh::editor {

struct EditMenuActions {
    std::function<void()> addEntity, deleteEntity;
};

class EditMenu {
public:
    static void Install(QMenuBar* bar, const EditMenuActions& actions);
};

} // namespace zenigh::editor
