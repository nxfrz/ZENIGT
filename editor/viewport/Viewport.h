#pragma once
#include <QWidget>

namespace zenigh::editor {

// Espace central. V0.1 : simple zone de remplacement, le rendu Vulkan n'est pas encore implémenté.
class Viewport : public QWidget {
public:
    explicit Viewport(QWidget* parent = nullptr) : QWidget(parent) {}

protected:
    void paintEvent(QPaintEvent* event) override;
};

} // namespace zenigh::editor
