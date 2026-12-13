#pragma once
#include <functional>

class QMenuBar;

namespace zenigh::editor {

struct FileMenuActions {
    std::function<void()> newScene, openScene, saveScene, quit;
};

class FileMenu {
public:
    static void Install(QMenuBar* bar, const FileMenuActions& actions);
};

} // namespace zenigh::editor
