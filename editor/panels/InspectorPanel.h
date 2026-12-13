#pragma once
#include <QWidget>
#include <functional>
#include "scene/Scene.h"

class QDoubleSpinBox;
class QLineEdit;

namespace zenigh::editor {

class InspectorPanel : public QWidget {
public:
    explicit InspectorPanel(QWidget* parent = nullptr);
    void SetTarget(Scene* scene, EntityId id);

    std::function<void()> onNameChanged;

private:
    void ApplyTransform();
    void ApplyName();

    Scene* scene_ = nullptr;
    EntityId id_{};
    bool updating_ = false;
    QLineEdit* name_ = nullptr;
    QDoubleSpinBox* pos_[3] = {};
    QDoubleSpinBox* rot_[3] = {};
    QDoubleSpinBox* scl_[3] = {};
};

} // namespace zenigh::editor
