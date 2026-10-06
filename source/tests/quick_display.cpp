#include "../quick_display.h"
#include <QtCore/QThread>
#include <QtWidgets/QApplication>
#include <QtQuickWidgets/QQuickWidget>
#include <QtGui/QImage>
#include <cstdio>

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); return 1; \
} } while (false)

static void settle() {
    for (int i = 0; i < 8; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(5);
    }
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"QML(import QtQuick 2.12
Item {
    width: 260; height: 130
    property string sourceName: "Template"
    property string exportedName: ""
    property string lastLink: ""
    Text {
        id: label
        objectName: "label"
        x: 10; y: 10; width: 220; height: 70
        text: parent.sourceName
        color: "white"; font.pixelSize: 20
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        onLinkActivated: parent.lastLink = link
        function exportName() { parent.exportedName = text }
    }
    TextInput { objectName: "editor"; y: 90; text: "Template"; color: "white" }
})QML", QUrl(QStringLiteral("file:///quick_display_fixture.qml")));
    QPointer<QQuickItem> root(qobject_cast<QQuickItem*>(component.create()));
    QPointer<QQuickItem> reference(qobject_cast<QQuickItem*>(component.create()));
    CHECK(root && reference);
    QQuickWidget window(&engine, nullptr), referenceWindow(&engine, nullptr);
    window.setClearColor(Qt::black); referenceWindow.setClearColor(Qt::black);
    window.resize(260, 130); referenceWindow.resize(260, 130);
    window.setContent(QUrl(), &component, root.data());
    referenceWindow.setContent(QUrl(), &component, reference.data());
    window.show(); referenceWindow.show();
    settle();
    auto* label = root->findChild<QQuickItem*>(QStringLiteral("label"));
    auto* referenceLabel = reference->findChild<QQuickItem*>(QStringLiteral("label"));
    auto* editor = root->findChild<QQuickItem*>(QStringLiteral("editor"));
    CHECK(label && referenceLabel && editor);
    const QImage sourceImage = window.grabFramebuffer();
    CHECK(!sourceImage.isNull());
    bool enabled = true;
    CharacterCreatorQuickDisplay::Manager manager([&](QQuickItem*, const QString& text) {
        if (!enabled) return QString();
        if (text == QLatin1String("Template")) return QStringLiteral("预设");
        if (text == QLatin1String("Custom")) return QStringLiteral("自定义");
        if (text == QLatin1String("<a href='asset://original'>Template</a>"))
            return QStringLiteral("<a href='asset://original'>预设</a>");
        return QString();
    });
    manager.observe(root.data());
    manager.observe(root.data());
    CHECK(manager.count() == 1);
    CHECK(!manager.displayFor(editor));
    auto* display = manager.displayFor(label);
    CHECK(display && display->property("text").toString() == QStringLiteral("预设"));
    CHECK(!label->flags().testFlag(QQuickItem::ItemHasContents));
    CHECK(label->property("text").toString() == QStringLiteral("Template"));
    CHECK(QMetaObject::invokeMethod(label, "exportName"));
    CHECK(root->property("exportedName").toString() == QStringLiteral("Template"));
    reference->setProperty("sourceName", QStringLiteral("预设"));
    settle();
    {
        const auto actual = window.grabFramebuffer();
        const auto expected = referenceWindow.grabFramebuffer();
        int a = 0, e = 0, different = 0;
        QRect bounds;
        for (int y = 0; y < actual.height(); ++y) for (int x = 0; x < actual.width(); ++x) {
            if (actual.pixelColor(x, y) != QColor(Qt::black)) ++a;
            if (expected.pixelColor(x, y) != QColor(Qt::black)) ++e;
            if (actual.pixel(x, y) != expected.pixel(x, y)) { ++different; bounds |= QRect(x, y, 1, 1); }
        }
        std::printf("pixels actual=%d reference=%d diff=%d region=%d,%d %dx%d display=%.0fx%.0f visible=%d\n", a,e,different,bounds.x(),bounds.y(),bounds.width(),bounds.height(),display->width(),display->height(),display->isVisible());
    }
    CHECK(window.grabFramebuffer() == referenceWindow.grabFramebuffer());
    CHECK(window.grabFramebuffer() != sourceImage);

    root->setProperty("sourceName", QStringLiteral("Custom"));
    reference->setProperty("sourceName", QStringLiteral("自定义"));
    settle();
    CHECK(display->property("text").toString() == QStringLiteral("自定义"));
    CHECK(label->property("text").toString() == QStringLiteral("Custom"));
    CHECK(QMetaObject::invokeMethod(label, "exportName"));
    CHECK(root->property("exportedName").toString() == QStringLiteral("Custom"));
    CHECK(window.grabFramebuffer() == referenceWindow.grabFramebuffer());

    enabled = false; manager.refresh();
    reference->setProperty("sourceName", QStringLiteral("Custom"));
    settle();
    CHECK(label->flags().testFlag(QQuickItem::ItemHasContents));
    CHECK(!display->isVisible());
    CHECK(window.grabFramebuffer() == referenceWindow.grabFramebuffer());
    enabled = true; manager.refresh();

    root->setProperty("sourceName", QStringLiteral("<a href='asset://original'>Template</a>"));
    reference->setProperty("sourceName", QStringLiteral("<a href='asset://original'>预设</a>"));
    settle();
    CHECK(window.grabFramebuffer() == referenceWindow.grabFramebuffer());
    CHECK(QMetaObject::invokeMethod(display, "linkActivated",
        Q_ARG(QString, QStringLiteral("asset://original"))));
    CHECK(root->property("lastLink").toString() == QStringLiteral("asset://original"));
    CHECK(label->property("text").toString().contains(QStringLiteral("Template")));

    label->setProperty("color", QColor(Qt::yellow));
    referenceLabel->setProperty("color", QColor(Qt::yellow));
    label->setWidth(90); referenceLabel->setWidth(90);
    settle();
    CHECK(window.grabFramebuffer() == referenceWindow.grabFramebuffer());

    label->resetWidth(); referenceLabel->resetWidth();
    root->setProperty("sourceName", QStringLiteral("Template"));
    reference->setProperty("sourceName", QStringLiteral("预设"));
    settle();
    CHECK(display->width() == display->implicitWidth());
    CHECK(label->property("text").toString() == QStringLiteral("Template"));
    CHECK(window.grabFramebuffer() == referenceWindow.grabFramebuffer());
    label->setWidth(90); referenceLabel->setWidth(90);
    root->setProperty("sourceName", QStringLiteral("UnmappedUserAsset"));
    reference->setProperty("sourceName", QStringLiteral("UnmappedUserAsset"));
    settle();
    CHECK(label->flags().testFlag(QQuickItem::ItemHasContents));
    CHECK(!display->isVisible());
    CHECK(window.grabFramebuffer() == referenceWindow.grabFramebuffer());
    delete root.data(); settle();
    CHECK(manager.count() == 0);
    std::printf("PASS Qt %s: native render equality, no double paint, source/export intact, dynamic text, toggle, rich links, appearance, editor and destruction\n", qVersion());
    return 0;
}
