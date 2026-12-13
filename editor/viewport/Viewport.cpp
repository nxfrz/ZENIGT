#include "viewport/Viewport.h"
#include <QLinearGradient>
#include <QPainter>

namespace zenigh::editor {

void Viewport::paintEvent(QPaintEvent*) {
    QPainter p(this);
    QLinearGradient g(0, 0, 0, height());
    g.setColorAt(0.0, QColor("#1b1b26"));
    g.setColorAt(1.0, QColor("#101013"));
    p.fillRect(rect(), g);
    p.setPen(QColor("#9aa0b4"));
    p.drawText(rect(), Qt::AlignCenter, "Viewport — rendu Vulkan non implémenté (V0.1)");
}

} // namespace zenigh::editor
