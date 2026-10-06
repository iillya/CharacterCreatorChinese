#include "../hook.cpp"
#include <QtGui/QImage>
#include <QtGui/QPicture>
#include <QtGui/QPixmap>
#include <QtGui/QStandardItemModel>
#include <QtCore/QTranslator>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>
#include <cstdio>
#include <QtWidgets/QStyleFactory>

class HostEnglishCatalog final : public QTranslator {
public:
    bool isEmpty() const override { return false; }
    QString translate(const char* context, const char* source,
                      const char* = nullptr, int = -1) const override {
        return QByteArray(context) == "SmartGallery" &&
            QByteArray(source) == "[CM2Plugin]Template Tab"
            ? QStringLiteral("Template") : QString();
    }
};

static void settle() {
    for (int i = 0; i < 4; ++i) QCoreApplication::processEvents();
}
static int fail(int step) {
    std::fprintf(stderr, "display-only regression failed at step %d\n", step);
    return step;
}
static QString capturedDrawText;
static void __fastcall captureDrawRect(QPainter* painter, const QRect& rect, int flags,
                                       const QString& text, QRect* bounds) {
    capturedDrawText = text;
    if (bounds) *bounds = painter->boundingRect(rect, flags, text);
}
static void __fastcall captureDrawRectF(QPainter* painter, const QRectF& rect, int flags,
                                       const QString& text, QRectF* bounds) {
    capturedDrawText = text;
    if (bounds) *bounds = painter->boundingRect(rect, flags, text);
}
static void __fastcall captureDrawXYWH(QPainter* painter, int x, int y, int w, int h,
                                      int flags, const QString& text, QRect* bounds) {
    captureDrawRect(painter, QRect(x,y,w,h), flags, text, bounds);
}
class WidgetPaintProbe final : public QWidget {
public:
    QRect expected;
    QRect observed;
    bool allBoundsMatch = false;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        const int flags = Qt::AlignLeft | Qt::AlignVCenter;
        expected = painter.boundingRect(rect(), flags, QStringLiteral("预设"));
        hookedDrawRect(&painter, rect(), flags, QStringLiteral("Template"), &observed);
        QRectF floating;
        hookedDrawRectFAlign(&painter, QRectF(rect()), flags, QStringLiteral("Template"), &floating);
        QRect coordinates;
        hookedDrawXYWH(&painter, 0, 0, width(), height(), flags, QStringLiteral("Template"), &coordinates);
        allBoundsMatch = observed == expected && coordinates == expected &&
            floating == painter.boundingRect(QRectF(rect()), flags, QStringLiteral("预设"));
    }
};

// Exercise the production style callbacks, including a temporary image cache.
static QString cacheDrawText;
static QString cacheStyleText;
static bool unrelatedCacheRetainsSource = true;
static void captureCacheDraw(QPainter*, const QRect&, int, const QString& text, QRect*) {
    cacheDrawText = text;
}
class CacheRecordingStyle final : public QProxyStyle {
public:
    void drawControl(ControlElement, const QStyleOption*, QPainter* painter,
                     const QWidget*) const override {
        QImage unrelated(300, 40, QImage::Format_ARGB32);
        QPainter exportPainter(&unrelated);
        hookedDrawRect(&exportPainter, unrelated.rect(), Qt::AlignLeft,
                       QStringLiteral("UV"), nullptr);
        proxy()->drawItemText(&exportPainter, unrelated.rect(), Qt::AlignLeft,
                             QPalette(), true, QStringLiteral("UV"));
        unrelatedCacheRetainsSource = unrelatedCacheRetainsSource &&
            cacheDrawText == QStringLiteral("UV") && cacheStyleText == QStringLiteral("UV");
        hookedDrawRect(painter, QRect(0, 0, 300, 40), Qt::AlignLeft,
                       QStringLiteral("UV"), nullptr);
        proxy()->drawItemText(painter, QRect(0, 0, 300, 40), Qt::AlignLeft,
                             QPalette(), true, QStringLiteral("UV"));
    }
    void drawPrimitive(PrimitiveElement, const QStyleOption* option, QPainter* painter,
                       const QWidget* widget) const override {
        drawControl(CE_PushButton, option, painter, widget);
    }
    void drawComplexControl(ComplexControl, const QStyleOptionComplex* option,
                            QPainter* painter, const QWidget* widget) const override {
        drawControl(CE_PushButton, option, painter, widget);
    }
    void drawItemText(QPainter*, const QRect&, int, const QPalette&, bool,
                      const QString& text, QPalette::ColorRole) const override {
        cacheStyleText = text;
    }
};
static bool checkDisplayCaches(const QString& target) {
    const auto previous = g_drawRect;
    g_drawRect = captureCacheDraw;
    ChineseProxyStyle style(new CacheRecordingStyle);
    QWidget owner;
    owner.setAttribute(Qt::WA_DontShowOnScreen);
    owner.show();
    QImage image(300, 40, QImage::Format_ARGB32);
    QPixmap pixmap(300, 40);
    QPicture picture;
    const QString source = QStringLiteral("UV");
    bool ok = true;
    for (QPaintDevice* device : {static_cast<QPaintDevice*>(&image),
                                static_cast<QPaintDevice*>(&pixmap),
                                static_cast<QPaintDevice*>(&picture)}) {
        QPainter painter(device);
        QStyleOption option;
        QStyleOptionComplex complex;
        const QString expected = device == &picture ? source : target;
        style.drawControl(QStyle::CE_PushButton, &option, &painter, &owner);
        ok = ok && cacheDrawText == expected && cacheStyleText == expected;
        style.drawPrimitive(QStyle::PE_PanelButtonCommand, &option, &painter, &owner);
        ok = ok && cacheDrawText == expected && cacheStyleText == expected;
        style.drawComplexControl(QStyle::CC_ComboBox, &complex, &painter, &owner);
        ok = ok && cacheDrawText == expected && cacheStyleText == expected;
        // The scope must not leak into an unrelated image/export operation.
        style.drawControl(QStyle::CE_PushButton, &option, &painter, nullptr);
        ok = ok && cacheDrawText == source && cacheStyleText == source;
        hookedDrawRect(&painter, image.rect(), Qt::AlignLeft, source, nullptr);
        ok = ok && cacheDrawText == source;
    }
    g_drawRect = previous;
    ok = ok && unrelatedCacheRetainsSource;
    std::printf("widget-owned style caches and unrelated export isolation: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    g_guiThreadId.store(GetCurrentThreadId());
    if (argc != 2) return fail(2);
    g_plugInDir = QString::fromLocal8Bit(argv[1]);
    loadDictionaries();
    g_translations["Template"] = QStringLiteral("预设").toUtf8().toStdString();
    g_translations["UV"] = QStringLiteral("纹理坐标与投影设置").toUtf8().toStdString();
    if (!checkDisplayCaches(QStringLiteral("纹理坐标与投影设置"))) return fail(14);
    app.setStyle(new ChineseProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))));
    QTabBar tabs;
    tabs.addTab(QStringLiteral("UV"));
    QTabBar reference;
    reference.addTab(QStringLiteral("纹理坐标与投影设置"));
    const QSize chineseTabSize = tabs.sizeHint();
    if (chineseTabSize != reference.sizeHint()) return fail(12);
    tabs.setShape(QTabBar::RoundedWest);
    reference.setShape(QTabBar::RoundedWest);
    if (tabs.sizeHint() != reference.sizeHint()) return fail(13);
    tabs.setShape(QTabBar::RoundedNorth);

    HostEnglishCatalog hostCatalog;
    app.installTranslator(&hostCatalog);
    const QString hostTranslation =
        QCoreApplication::translate("SmartGallery", "[CM2Plugin]Template Tab");
    if (hostTranslation != QStringLiteral("Template")) return fail(3);

    QLabel label(QStringLiteral("Template"));
    QStandardItemModel model(1, 1);
    model.setData(model.index(0, 0), QStringLiteral("Template"));
    QComboBox combo;
    combo.addItem(QStringLiteral("Template"));
    applyWidget(&combo);

    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQuick 2.12\nItem { property string source: \"Template\"; "
        "Text { objectName: \"plain\"; text: parent.source } "
        "Text { objectName: \"catalog\"; text: qsTr(\"[CM2Plugin]Template Tab\") } }",
        QUrl(QStringLiteral("file:///SmartGallery.qml")));
    auto* root = qobject_cast<QQuickItem*>(component.create());
    if (!root) {
        std::fprintf(stderr, "%s\n", qPrintable(component.errorString()));
        return fail(4);
    }
    QObject* plain = root->findChild<QObject*>(QStringLiteral("plain"));
    QObject* catalog = root->findChild<QObject*>(QStringLiteral("catalog"));
    if (!plain || !catalog) return fail(5);

    auto sourceUnchanged = [&] {
        return label.text() == QStringLiteral("Template") &&
            model.data(model.index(0, 0)).toString() == QStringLiteral("Template") &&
            combo.itemText(0) == QStringLiteral("Template") &&
            QCoreApplication::translate("SmartGallery", "[CM2Plugin]Template Tab") ==
                hostTranslation &&
            plain->property("text").toString() == root->property("source").toString() &&
            catalog->property("text").toString() == hostTranslation &&
            !plain->property("charactercreator_text_source").isValid() &&
            !plain->property("charactercreator_text_rendered").isValid();
    };

    if (!sourceUnchanged()) return fail(6);
    toggleTranslation();
    settle();
    if (!sourceUnchanged() || g_enabled) return fail(7);
    if (tabs.sizeHint().width() >= chineseTabSize.width() ||
        tabs.tabText(0) != QStringLiteral("UV")) return fail(14);
    root->setProperty("source", QStringLiteral("Custom"));
    if (!sourceUnchanged()) return fail(8);
    toggleTranslation();
    settle();
    if (!sourceUnchanged() || !g_enabled) return fail(9);
    if (tabs.sizeHint() != chineseTabSize ||
        tabs.tabText(0) != QStringLiteral("UV")) return fail(15);

    g_drawRect = &captureDrawRect;
    g_drawRectFAlign = &captureDrawRectF;
    g_drawXYWH = &captureDrawXYWH;
    const QRect target(0, 0, 180, 36);
    const int flags = Qt::AlignLeft | Qt::AlignVCenter;
    WidgetPaintProbe probe;
    probe.resize(target.size());
    probe.show();
    settle();
    capturedDrawText.clear();
    probe.grab();
    if (!probe.allBoundsMatch ||
        capturedDrawText != QStringLiteral("预设")) return fail(10);

    auto offscreenSource = [&](QPaintDevice* device) {
        QPainter painter(device);
        capturedDrawText.clear();
        QRect observed;
        hookedDrawRect(&painter, target, flags, QStringLiteral("Template"), &observed);
        const QRect source = painter.boundingRect(target, flags, QStringLiteral("Template"));
        if (capturedDrawText != QStringLiteral("Template") || observed != source) return false;
        QRectF floating;
        hookedDrawRectFAlign(&painter, QRectF(target), flags, QStringLiteral("Template"), &floating);
        if (capturedDrawText != QStringLiteral("Template") ||
            floating != painter.boundingRect(QRectF(target), flags, QStringLiteral("Template"))) return false;
        hookedDrawXYWH(&painter, 0, 0, target.width(), target.height(), flags,
                       QStringLiteral("Template"), &observed);
        return capturedDrawText == QStringLiteral("Template") && observed == source;
    };
    QImage image(180, 36, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPixmap pixmap(180, 36);
    pixmap.fill(Qt::white);
    QPicture picture;
    if (!offscreenSource(&image) || !offscreenSource(&pixmap) ||
        !offscreenSource(&picture)) return fail(11);
    delete root;
    std::printf("PASS: host source retained; QWidget paint localized; image/pixmap/picture paint source on Qt %s\n", qVersion());
    return 0;
}
