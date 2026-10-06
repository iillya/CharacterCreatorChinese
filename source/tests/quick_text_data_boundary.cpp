#include <QtCore/QCoreApplication>
#include <QtCore/QMetaObject>
#include <QtCore/QScopedPointer>
#include <QtGui/QGuiApplication>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>

#include <cstdio>

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); \
    return 1; \
} } while (false)

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"(
import QtQuick 2.12
Item {
    id: root
    property string sourceName: "Template"
    property string exportedName: ""
    Text {
        id: label
        objectName: "displayLabel"
        text: root.sourceName
        function exportName() { root.exportedName = text }
    }
}
)", QUrl(QStringLiteral("file:///quick_text_data_boundary.qml")));
    QScopedPointer<QObject> root(component.create());
    if (!root) {
        std::fprintf(stderr, "%s\n", qPrintable(component.errorString()));
        return 1;
    }
    QObject* label = root->findChild<QObject*>(QStringLiteral("displayLabel"));
    CHECK(label);
    CHECK(root->property("sourceName").toString() == QStringLiteral("Template"));
    CHECK(label->property("text").toString() == QStringLiteral("Template"));

    // The former hook wrote the translation into this visual Text property.
    // The source binding and model value survive, but a legitimate QML action
    // can still read the displayed Text as an export/command operand.
    CHECK(label->setProperty("text", QStringLiteral("预设")));
    CHECK(root->property("sourceName").toString() == QStringLiteral("Template"));
    CHECK(label->property("text").toString() == QStringLiteral("预设"));
    CHECK(QMetaObject::invokeMethod(label, "exportName"));
    CHECK(root->property("exportedName").toString() == QStringLiteral("预设"));

    // Qt restores the binding when its source changes. Binding survival alone
    // therefore does not prove that writing Text.text is data-safe.
    CHECK(root->setProperty("sourceName", QStringLiteral("Custom")));
    QCoreApplication::processEvents();
    CHECK(label->property("text").toString() == QStringLiteral("Custom"));
    CHECK(root->property("exportedName").toString() == QStringLiteral("预设"));
    std::puts("PASS: QQuickText.text write can enter an export value despite a live binding");
    return 0;
}
