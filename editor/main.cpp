#include <QApplication>
#include "MainWindow.h"
#include "core/Engine.h"
#include "themes/ThemeManager.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);

    zenigh::Engine engine;
    engine.Initialize();

    zenigh::editor::ThemeManager::ApplyDark(app);

    zenigh::editor::MainWindow window;
    window.resize(1400, 850);
    window.show();

    const int rc = app.exec();
    engine.Shutdown();
    return rc;
}
