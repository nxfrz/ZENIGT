#include "panels/HierarchyPanel.h"
#include <QSignalBlocker>

namespace zenigh::editor {

HierarchyPanel::HierarchyPanel(QWidget* parent) : QTreeWidget(parent) {
    setHeaderHidden(true);
    setSelectionMode(QAbstractItemView::SingleSelection);
    connect(this, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (onSelectionChanged) onSelectionChanged();
    });
}

void HierarchyPanel::Refresh() {
    QSignalBlocker blocker(this);   // évite les notifications pendant la reconstruction
    clear();
    if (!scene_) return;
    for (EntityId id : scene_->Entities()) {
        auto* item = new QTreeWidgetItem(this);
        item->setText(0, QString::fromStdString(scene_->Wrap(id).Name()));
        item->setData(0, Qt::UserRole, QVariant::fromValue<qulonglong>(id.Key()));
    }
}

EntityId HierarchyPanel::SelectedEntity() const {
    const auto items = selectedItems();
    if (items.isEmpty()) return EntityId{};
    return EntityId::FromKey(items.first()->data(0, Qt::UserRole).toULongLong());
}

} // namespace zenigh::editor
