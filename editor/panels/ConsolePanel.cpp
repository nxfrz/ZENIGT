#include "panels/ConsolePanel.h"
#include <QMetaObject>
#include "core/Logger.h"

namespace zenigh::editor {

ConsolePanel::ConsolePanel(QWidget* parent) : QPlainTextEdit(parent) {
    setReadOnly(true);
    setMaximumBlockCount(5000);
    Logger::SetSink([this](LogLevel level, std::string_view message) {
        const QString line = QString("[%1] %2")
                                 .arg(QString::fromLatin1(ToString(level)),
                                      QString::fromUtf8(message.data(), qsizetype(message.size())));
        QMetaObject::invokeMethod(this, [this, line] { appendPlainText(line); }, Qt::QueuedConnection);
    });
}

ConsolePanel::~ConsolePanel() { Logger::SetSink({}); }

} // namespace zenigh::editor
