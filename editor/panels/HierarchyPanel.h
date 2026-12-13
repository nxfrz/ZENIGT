#pragma once
#include <QTreeWidget>
#include <functional>
#include "ecs/EntityManager.h"
#include "scene/Scene.h"

namespace zenigh::editor {

class HierarchyPanel : public QTreeWidget {
public:
    explicit HierarchyPanel(QWidget* parent = nullptr);
    void SetScene(Scene* scene) { scene_ = scene; }
    void Refresh();
    EntityId SelectedEntity() const;

    std::function<void()> onSelectionChanged;

private:
    Scene* scene_ = nullptr;
};

} // namespace zenigh::editor
