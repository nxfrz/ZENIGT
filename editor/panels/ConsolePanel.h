#pragma once
#include <QPlainTextEdit>

namespace zenigh::editor {

// Affiche les messages du Logger du moteur (thread-safe).
class ConsolePanel : public QPlainTextEdit {
public:
    explicit ConsolePanel(QWidget* parent = nullptr);
    ~ConsolePanel() override;
};

} // namespace zenigh::editor
