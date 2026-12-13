#pragma once

#include <QWidget>
#include <QString>

namespace zenigh::editor {

// Zone de travail de l'éditeur. Le rendu temps réel final sera branché ici.
class Viewport : public QWidget {
public:
    explicit Viewport(QWidget* parent = nullptr);
    void SetViewMode(const QString& mode);
    QString ViewMode() const { return mode_; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString mode_ = "3D";
};

} // namespace zenigh::editor
