#include "panels/AssetBrowserPanel.h"
#include <QDir>

namespace zenigh::editor {

void AssetBrowserPanel::SetRoot(const QString& directory) {
    clear();
    QDir dir(directory);
    if (!dir.exists()) {
        addItem("(dossier introuvable)");
        return;
    }
    const auto entries = dir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot,
                                       QDir::DirsFirst | QDir::Name);
    for (const QString& name : entries) {
        const bool isDir = QFileInfo(dir.filePath(name)).isDir();
        addItem(isDir ? name + "/" : name);
    }
}

} // namespace zenigh::editor
