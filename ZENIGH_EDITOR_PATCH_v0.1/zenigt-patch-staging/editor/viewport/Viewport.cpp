#include "viewport/Viewport.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPen>

namespace zenigh::editor {

Viewport::Viewport(QWidget* parent) : QWidget(parent) {
    setMinimumSize(420, 300);
    setAutoFillBackground(false);
}

void Viewport::SetViewMode(const QString& mode) {
    if (mode_ == mode) return;
    mode_ = mode;
    update();
}

void Viewport::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient background(0, 0, 0, height());
    background.setColorAt(0.0, QColor("#171923"));
    background.setColorAt(1.0, QColor("#0d0f15"));
    p.fillRect(rect(), background);

    const QPointF center(width() / 2.0, height() / 2.0 + 24.0);
    p.save();
    p.setClipRect(rect().adjusted(1, 1, -1, -1));
    QPen gridPen(QColor("#303544"));
    gridPen.setWidth(1);
    p.setPen(gridPen);

    if (mode_ == "2D") {
        const int spacing = 32;
        const int startX = (width() / 2) % spacing;
        const int startY = (height() / 2) % spacing;
        for (int x = startX; x < width(); x += spacing) p.drawLine(x, 0, x, height());
        for (int y = startY; y < height(); y += spacing) p.drawLine(0, y, width(), y);
        p.setPen(QPen(QColor("#e16b75"), 2));
        p.drawLine(0, int(center.y()), width(), int(center.y()));
        p.setPen(QPen(QColor("#69c7a5"), 2));
        p.drawLine(int(center.x()), 0, int(center.x()), height());
        p.setPen(QColor("#d9deeb"));
        p.drawRoundedRect(QRectF(center.x() - 65, center.y() - 42, 130, 84), 8, 8);
        p.setPen(QColor("#8e98ad"));
        p.drawText(QRect(0, height() - 34, width(), 20), Qt::AlignCenter,
                   "Grille 2D  •  aperçu de composition");
    } else if (mode_ == "VR") {
        p.setPen(QPen(QColor("#424b60"), 2));
        const QRectF leftLens(center.x() - 112, center.y() - 62, 100, 124);
        const QRectF rightLens(center.x() + 12, center.y() - 62, 100, 124);
        p.drawRoundedRect(leftLens, 34, 34);
        p.drawRoundedRect(rightLens, 34, 34);
        p.setPen(QPen(QColor("#7d68ff"), 2));
        p.drawArc(leftLens.adjusted(10, 10, -10, -10), 25 * 16, 130 * 16);
        p.drawArc(rightLens.adjusted(10, 10, -10, -10), 25 * 16, 130 * 16);
        p.setPen(QColor("#d9deeb"));
        p.drawText(QRect(0, int(center.y() + 88), width(), 24), Qt::AlignCenter,
                   "ESPACE VR  •  aperçu de casque (runtime VR non connecté)");
    } else {
        // Grille en perspective pour donner un repère spatial à la scène.
        const QPointF horizon(width() / 2.0, height() * 0.34);
        for (int i = -10; i <= 10; ++i) {
            const qreal bottomX = width() / 2.0 + i * width() * 0.075;
            p.drawLine(horizon, QPointF(bottomX, height()));
        }
        for (int i = 1; i <= 12; ++i) {
            const qreal t = qreal(i) / 12.0;
            const qreal y = horizon.y() + (height() - horizon.y()) * t * t;
            p.drawLine(QPointF(0, y), QPointF(width(), y));
        }
        p.setPen(QPen(QColor("#e16b75"), 2));
        p.drawLine(QPointF(0, center.y()), QPointF(width(), center.y()));
        p.setPen(QPen(QColor("#69c7a5"), 2));
        p.drawLine(QPointF(center.x(), horizon.y()), QPointF(center.x(), height()));
        p.setPen(QColor("#d9deeb"));
        p.drawEllipse(QRectF(center.x() - 34, center.y() - 34, 68, 68));
        p.setPen(QColor("#8e98ad"));
        p.drawText(QRect(0, height() - 34, width(), 20), Qt::AlignCenter,
                   "Grille 3D  •  aperçu de scène");
    }

    p.restore();
    p.setPen(QColor("#aeb6c8"));
    p.drawText(QRect(18, 14, width() - 36, 24), Qt::AlignLeft | Qt::AlignVCenter,
               mode_ + "  /  VIEWPORT");
    p.setPen(QColor("#657087"));
    p.drawText(QRect(18, 38, width() - 36, 20), Qt::AlignLeft | Qt::AlignVCenter,
               "Rendu final en cours de développement");
}

} // namespace zenigh::editor
