#include <QtCore/QFile>
#include <QtCore/QTimer>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTranslator>
#include <QtGui/QKeyEvent>
#include <QtGui/QImage>
#include <QtQml/QQmlComponent>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickView>
#include <QtQuickWidgets/QQuickWidget>
#include <QtWidgets/QApplication>
#include <QtGui/QFontMetrics>
#include "../hotkey_config.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// Isolated host fixture. The real launcher injects the real release DLL;
// no installed Character Creator process, input device or registry is used.
class SmokeEnglishCatalog final : public QTranslator {
public:
    bool isEmpty() const override { return false; }
    QString translate(const char* context, const char* source,
                      const char* = nullptr, int = -1) const override {
        return QByteArray(context) == "SmartGallery" &&
            QByteArray(source) == "[CM2Plugin]Template Tab" ? QStringLiteral("Template") : QString();
    }
};

static QString displayedText(QObject* source) {
    if (!source) return {};
    const auto* display = source->findChild<QQuickItem*>(QStringLiteral("__cc_render_overlay"));
    return display && display->isVisible() ? display->property("text").toString()
        : source->property("text").toString();
}

int main(int argc, char** argv) {
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    const int toggleKey = ChineseHotkeyConfig::load(
        ChineseHotkeyConfig::path(QStringLiteral("CharacterCreatorChinese")));
    if (app.arguments().size() != 2) return 2;
    SmokeEnglishCatalog english;
    app.installTranslator(&english);
    QQuickWidget view;
    QQmlComponent component(view.engine());
    view.setResizeMode(QQuickWidget::SizeRootObjectToView);
    component.setData("import QtQuick 2.12\nRectangle { property int minimumWidth:590; property int minimumHeight:500; "
        "width:minimumWidth; height:minimumHeight; color:\"#282828\"; property string source: \"Stylized\"; "
        "Text { objectName: \"label\"; text: parent.source } "
        "Text { objectName: \"resourceLabel\"; y:24; text:\"Top\" } "
        "Text { objectName: \"rawCatalog\"; y:48; text:\"[CM2Plugin]Template Tab\" } }",
        QUrl(QStringLiteral("qrc:/plugin/CCContentManager2/qml/SmartGallery.qml")));
    auto* root = qobject_cast<QQuickItem*>(component.create());
    if (!root) return 3;
    view.setContent(QUrl(), &component, root);
    view.resize(582, 865);
    view.show();
    QQuickView contentView;
    contentView.setResizeMode(QQuickView::SizeRootObjectToView);
    QQmlComponent contentComponent(contentView.engine());
    contentComponent.setData("import QtQuick 2.12\nRectangle { property int minimumWidth:590; "
        "property int minimumHeight:500; width:minimumWidth; height:minimumHeight; "
        "color:\"#282828\"; Text { text:qsTr(\"Template\") } }", QUrl());
    auto* contentRoot = qobject_cast<QQuickItem*>(contentComponent.create());
    if (!contentRoot) return 5;
    contentView.setContent(QUrl(), &contentComponent, contentRoot);
    contentView.resize(582,865);
    contentView.show();
    QQuickView hiddenView;
    hiddenView.setResizeMode(QQuickView::SizeRootObjectToView);
    QQmlComponent hiddenComponent(hiddenView.engine());
    hiddenComponent.setData("import QtQuick 2.12\nItem { width:590; height:500; "
        "Text { objectName:\"catalog\"; text:qsTr(\"[CM2Plugin]Template Tab\") } }",
        QUrl(QStringLiteral("qrc:/plugin/CCContentManager2/qml/SmartGallery.qml")));
    auto* hiddenRoot = qobject_cast<QQuickItem*>(hiddenComponent.create());
    if (!hiddenRoot) return 6;
    hiddenView.setContent(hiddenComponent.url(), &hiddenComponent, hiddenRoot);
    hiddenView.resize(582,865);
    QWidget latePanel;
    HMODULE lateModule = nullptr;
    QTimer::singleShot(400, &app, [&] {
        const auto path = (app.applicationDirPath() + QStringLiteral("/LateMetrics.dll")).toStdWString();
        lateModule = LoadLibraryW(path.c_str());
        latePanel.show();
        QQmlComponent lateComponent(view.engine());
        lateComponent.setData("import QtQuick 2.12\nText { objectName: \"lateQuickLabel\"; "
            "y:72; text:\"Template\" }", QUrl());
        if (auto* late = qobject_cast<QQuickItem*>(lateComponent.create())) {
            late->QObject::setParent(root);
            late->setParentItem(root);
        }
    });
    QTimer::singleShot(800, &app, [&] {
        QObject* label = root->findChild<QObject*>(QStringLiteral("label"));
        QObject* resourceLabel = root->findChild<QObject*>(QStringLiteral("resourceLabel"));
        QJsonObject diagnostics{{"label",label ? label->property("text").toString() : QString()},
            {"startupW",contentRoot->width()},{"startupH",contentRoot->height()}};
        bool passed = label && resourceLabel &&
            resourceLabel->property("text").toString() == QStringLiteral("Top") &&
            label->property("text").toString() == QStringLiteral("Stylized") &&
            displayedText(resourceLabel) == QStringLiteral("上衣") &&
            displayedText(label) == QStringLiteral("风格化") &&
            contentRoot->size() == QSizeF(contentView.size());
        QObject* rawCatalog = root->findChild<QObject*>(QStringLiteral("rawCatalog"));
        QObject* lateQuickLabel = root->findChild<QObject*>(QStringLiteral("lateQuickLabel"));
        passed = passed && rawCatalog && lateQuickLabel &&
            rawCatalog->property("text").toString() == QStringLiteral("[CM2Plugin]Template Tab") &&
            displayedText(rawCatalog) == QStringLiteral("预设") &&
            lateQuickLabel->property("text").toString() == QStringLiteral("Template") &&
            displayedText(lateQuickLabel) == QStringLiteral("预设");
        using LateAdvance = int (*)(const QFontMetrics*, const QString&);
        using OriginalAdvance = int (__fastcall*)(const QFontMetrics*, const QString&, int);
        const auto lateAdvance = lateModule
            ? reinterpret_cast<LateAdvance>(GetProcAddress(lateModule, "lateAdvance")) : nullptr;
        const auto original = reinterpret_cast<OriginalAdvance>(GetProcAddress(GetModuleHandleW(L"Qt5Gui.dll"),
            "?horizontalAdvance@QFontMetrics@@QEBAHAEBVQString@@H@Z"));
        const QFontMetrics metrics(app.font());
        passed = passed && lateAdvance && original &&
            lateAdvance(&metrics, QStringLiteral("Stylized")) ==
                original(&metrics, QStringLiteral("Stylized"), -1);
        diagnostics.insert("preTogglePass",passed);
        if (label) {
            root->setProperty("source", QStringLiteral(" Total : 11"));
            for (int i=0; i<4; ++i) app.processEvents();
            passed = passed && label->property("text").toString() == QStringLiteral(" Total : 11") &&
                displayedText(label) == QStringLiteral("总计：11");
            diagnostics.insert("dynamic", displayedText(label));
            diagnostics.insert("dynamicPass", passed);
            QKeyEvent off(QEvent::KeyPress, toggleKey, Qt::NoModifier);
            QApplication::sendEvent(&view, &off);
            passed = passed && label->property("text").toString() == QStringLiteral(" Total : 11");
            passed = passed && displayedText(label) == QStringLiteral(" Total : 11");
            passed = passed && resourceLabel && resourceLabel->property("text").toString() == QStringLiteral("Top");
            passed = passed && contentRoot->size() == QSizeF(contentView.size());
            diagnostics.insert("off", displayedText(label));
            diagnostics.insert("offPass", passed);
            hiddenView.show();
            for (int i=0; i<4; ++i) app.processEvents();
            QObject* hiddenLabel = hiddenRoot->findChild<QObject*>(QStringLiteral("catalog"));
            passed = passed && hiddenLabel &&
                hiddenLabel->property("text").toString() == QStringLiteral("Template") &&
                hiddenRoot->size() == QSizeF(hiddenView.size());
            diagnostics.insert("hiddenOff", displayedText(hiddenLabel));
            diagnostics.insert("hiddenOffSizeW", hiddenRoot->width());
            diagnostics.insert("hiddenOffSizeH", hiddenRoot->height());
            diagnostics.insert("hiddenOffPass", passed);
            hiddenView.hide();
            QKeyEvent on(QEvent::KeyPress, toggleKey, Qt::NoModifier);
            QApplication::sendEvent(&view, &on);
            passed = passed && label->property("text").toString() == QStringLiteral(" Total : 11") &&
                displayedText(label) == QStringLiteral("总计：11") &&
                root->property("source").toString() == QStringLiteral(" Total : 11");
            passed = passed && contentRoot->size() == QSizeF(contentView.size());
            passed = passed && resourceLabel && resourceLabel->property("text").toString() == QStringLiteral("Top") &&
                displayedText(resourceLabel) == QStringLiteral("上衣");
            hiddenView.show();
            for (int i=0; i<4; ++i) app.processEvents();
            passed = passed && hiddenLabel &&
                hiddenLabel->property("text").toString() == QStringLiteral("Template") &&
                displayedText(hiddenLabel) == QStringLiteral("预设") &&
                hiddenRoot->size() == QSizeF(hiddenView.size());
            diagnostics.insert("hiddenPanelPass",passed);
            diagnostics.insert("on", displayedText(label));
            diagnostics.insert("hiddenOn", displayedText(hiddenLabel));
        }
        // A caller releasing its LoadLibrary reference must not unmap code
        // still used by import hooks and the host's queued UI callbacks.
        HMODULE hookModule = GetModuleHandleW(L"CharacterCreatorChineseHook.dll");
        const bool retained = hookModule && FreeLibrary(hookModule) &&
            GetModuleHandleW(L"CharacterCreatorChineseHook.dll") == hookModule;
        diagnostics.insert("hookRetained", retained);
        passed = passed && retained;
        // Offscreen platforms cannot grab a native QQuickView window. The
        // widget view uses the same scene graph and permits a full render here.
        const QImage contentImage = view.grab().toImage();
        diagnostics.insert("postTogglePass",passed);
        diagnostics.insert("resourceLabel", resourceLabel ? resourceLabel->property("text").toString() : QString());
        diagnostics.insert("finalW",contentRoot->width()); diagnostics.insert("finalH",contentRoot->height());
        diagnostics.insert("imageW",contentImage.width()); diagnostics.insert("imageH",contentImage.height());
        if (!contentImage.isNull()) {
            diagnostics.insert("bottomColor",contentImage.pixelColor(contentImage.width()/2,contentImage.height()-10).name());
        }
        passed = passed && !contentImage.isNull() &&
            contentImage.pixelColor(contentImage.width()/2, contentImage.height()-10) == QColor("#282828");
        QFile diagnosticFile(app.arguments().at(1)+QStringLiteral(".json"));
        if (diagnosticFile.open(QIODevice::WriteOnly)) diagnosticFile.write(QJsonDocument(diagnostics).toJson());
        QFile result(app.arguments().at(1));
        if (!result.open(QIODevice::WriteOnly)) app.exit(4);
        else {
            result.write(passed ? "PASS" : "FAIL");
            result.close();
            app.exit(passed ? 0 : 1);
        }
    });
    const int status = app.exec();
    if (lateModule) FreeLibrary(lateModule);
    return status;
}
