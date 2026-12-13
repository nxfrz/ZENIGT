#pragma once
#include <QApplication>
#include <QFile>
#include <QString>
#include "core/Logger.h"

namespace zenigh::editor {

class ThemeManager {
public:
    // Charge themes/DarkTheme.qss situé à côté de l'exécutable.
    static bool ApplyDark(QApplication& app) {
        const QString path = QApplication::applicationDirPath() + "/themes/DarkTheme.qss";
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            Logger::Warn("Thème introuvable : " + path.toStdString());
            return false;
        }
        app.setStyleSheet(QString::fromUtf8(file.readAll()));
        return true;
    }
};

} // namespace zenigh::editor
