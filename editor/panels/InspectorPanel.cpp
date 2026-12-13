#include "panels/InspectorPanel.h"
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>

namespace zenigh::editor {
namespace {

QWidget* MakeVecRow(QDoubleSpinBox** spins, double step) {
    auto* row = new QWidget;
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    for (int i = 0; i < 3; ++i) {
        spins[i] = new QDoubleSpinBox;
        spins[i]->setRange(-100000.0, 100000.0);
        spins[i]->setDecimals(3);
        spins[i]->setSingleStep(step);
        layout->addWidget(spins[i]);
    }
    return row;
}

} // namespace

InspectorPanel::InspectorPanel(QWidget* parent) : QWidget(parent) {
    auto* form = new QFormLayout(this);
    name_ = new QLineEdit;
    form->addRow("Nom", name_);
    form->addRow("Position", MakeVecRow(pos_, 0.1));
    form->addRow("Rotation", MakeVecRow(rot_, 1.0));
    form->addRow("Échelle", MakeVecRow(scl_, 0.1));

    connect(name_, &QLineEdit::editingFinished, this, [this] { ApplyName(); });
    QDoubleSpinBox** groups[] = {pos_, rot_, scl_};
    for (QDoubleSpinBox** group : groups)
        for (int i = 0; i < 3; ++i)
            connect(group[i], &QDoubleSpinBox::valueChanged, this, [this](double) { ApplyTransform(); });
    SetTarget(nullptr, EntityId{});
}

void InspectorPanel::SetTarget(Scene* scene, EntityId id) {
    scene_ = scene;
    id_ = id;
    const bool valid = scene_ && scene_->GetWorld().IsAlive(id_);
    setEnabled(valid);
    updating_ = true;
    if (valid) {
        Entity e = scene_->Wrap(id_);
        name_->setText(QString::fromStdString(e.Name()));
        if (Transform* t = e.GetTransform()) {
            pos_[0]->setValue(t->position.x); pos_[1]->setValue(t->position.y); pos_[2]->setValue(t->position.z);
            rot_[0]->setValue(t->rotation.x); rot_[1]->setValue(t->rotation.y); rot_[2]->setValue(t->rotation.z);
            scl_[0]->setValue(t->scale.x);    scl_[1]->setValue(t->scale.y);    scl_[2]->setValue(t->scale.z);
        }
    } else {
        name_->clear();
    }
    updating_ = false;
}

void InspectorPanel::ApplyTransform() {
    if (updating_ || !scene_) return;
    Transform* t = scene_->Wrap(id_).GetTransform();
    if (!t) return;
    t->position = {float(pos_[0]->value()), float(pos_[1]->value()), float(pos_[2]->value())};
    t->rotation = {float(rot_[0]->value()), float(rot_[1]->value()), float(rot_[2]->value())};
    t->scale    = {float(scl_[0]->value()), float(scl_[1]->value()), float(scl_[2]->value())};
}

void InspectorPanel::ApplyName() {
    if (updating_ || !scene_) return;
    scene_->Wrap(id_).SetName(name_->text().toStdString());
    if (onNameChanged) onNameChanged();
}

} // namespace zenigh::editor
