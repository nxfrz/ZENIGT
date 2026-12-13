#pragma once
#include <QListWidget>
#include <QString>

namespace zenigh::editor {

// Liste le contenu d'un dossier. (V0.1 : pas encore de prévisualisation ni d'import.)
class AssetBrowserPanel : public QListWidget {
public:
    explicit AssetBrowserPanel(QWidget* parent = nullptr) : QListWidget(parent) {}
    void SetRoot(const QString& directory);
};

} // namespace zenigh::editor
