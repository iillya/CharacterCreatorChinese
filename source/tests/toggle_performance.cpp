#if defined(CHARACTERCREATOR_TOGGLE_BASELINE)
#include "../../build/toggle-performance/hook_before.cpp"
#else
#include "../hook.cpp"
#endif
#include <QtCore/QElapsedTimer>
#include <QtCore/QTranslator>
#include <QtQml/QQmlComponent>
#include <QtQuick/QQuickView>
#include <QtWidgets/QVBoxLayout>
#include <cstdio>
#include <memory>

class ToggleEnglishCatalog final : public QTranslator {
public:
    bool isEmpty() const override { return false; }
    QString translate(const char* context, const char* source,
                      const char* = nullptr, int = -1) const override {
        return QByteArray(context) == "SmartGallery" &&
            QByteArray(source) == "[CM2Plugin]Template Tab" ? QStringLiteral("Template") : QString();
    }
};

template <typename Task>
static double timed(Task task) {
    QElapsedTimer timer;
    timer.start();
    task();
    return timer.nsecsElapsed() / 1000000.0;
}

static void settle() {
    for (int i = 0; i < 4; ++i) QCoreApplication::processEvents();
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
#if !defined(CHARACTERCREATOR_TOGGLE_BASELINE)
    g_guiThreadId.store(GetCurrentThreadId());
#endif
    if (argc != 2) return 2;
    g_plugInDir = QString::fromLocal8Bit(argv[1]);
    loadDictionaries();
    ToggleEnglishCatalog english;
    app.installTranslator(&english);
#if defined(CHARACTERCREATOR_TOGGLE_BASELINE)
    installQtSourceTranslator(&app);
#endif
    app.installEventFilter(new TranslatorFilter(&app));
#if defined(CHARACTERCREATOR_TOGGLE_BASELINE)
    installQuickTextObserver(&app);
#else
    g_quickDisplays = new CharacterCreatorQuickDisplay::Manager(translatedQuickText, &app);
#endif
    installDrawTextHooks();
#if defined(CHARACTERCREATOR_TOGGLE_BASELINE)
    installFontMeasurementHooks();
#else
    WidgetDisplayMetrics::install([](const QString& text) {
        return hasLayoutPadding(text) ? QString() : translated(text);
    });
#endif

    QMainWindow main;
    main.setObjectName(QStringLiteral("MainWindow"));
    main.menuBar()->addMenu(QStringLiteral("File"));
    main.menuBar()->addMenu(QStringLiteral("Help"));
    auto* panel = new QWidget(&main);
    auto* layout = new QVBoxLayout(panel);
    main.setCentralWidget(panel);
    main.setStyleSheet(QStringLiteral("QPushButton { padding:6px; border:1px solid #555; }"));
    for (int i = 0; i < 1200; ++i) {
        auto* button = new QPushButton(QStringLiteral("Template"), panel);
        if (i < 12) layout->addWidget(button);
        else button->hide();
    }
    main.resize(400, 700);
    main.show();
    std::vector<std::unique_ptr<QQuickView>> views;
    for (int i = 0; i < 12; ++i) {
        auto view = std::make_unique<QQuickView>();
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        QQmlComponent component(view->engine());
        component.setData("import QtQuick 2.12\nItem { width:590; height:500; "
            "Repeater { model:300; Text { text:qsTr(\"[CM2Plugin]Template Tab\"); "
            "x:index%10*55; y:Math.floor(index/10)*20 } } }",
            QUrl(QStringLiteral("qrc:/plugin/CCContentManager2/qml/SmartGallery.qml")));
        auto* root = qobject_cast<QQuickItem*>(component.create());
        if (!root) return 3;
        view->setContent(component.url(), &component, root);
        view->resize(582, 865);
        // Retained hidden panels are realistic in docked host applications.
        if (i < 4) view->show();
        views.push_back(std::move(view));
    }
#if defined(CHARACTERCREATOR_TOGGLE_BASELINE)
    refreshQuickText();
#else
    scanQuickDisplays();
    if (!g_quickDisplays || g_quickDisplays->count() != 3600) return 4;
#endif
    settle();
    std::vector<double> englishTimes, chineseTimes;
    for (int i = 0; i < 8; ++i) {
        const double ms = timed([] { toggleTranslation(); settle(); });
        if (i >= 2) (g_enabled ? chineseTimes : englishTimes).push_back(ms);
    }
    auto median = [](std::vector<double> values) {
        std::sort(values.begin(), values.end());
        return values[values.size() / 2];
    };
    g_enabled = false;
    double catalogMs = 0, engineMs = 0, scanMs = 0, fontMs = 0;
#if defined(CHARACTERCREATOR_TOGGLE_BASELINE)
    catalogMs = timed([] { promoteQtSourceTranslator(); });
    engineMs = timed([] { retranslateQuickEngines(); });
    scanMs = timed([] { refreshQuickText(); });
    fontMs = timed([] {
        for (const auto& widget : guardedObjects(QApplication::allWidgets())) {
            if (!widget) continue;
            QEvent event(QEvent::FontChange);
            QApplication::sendEvent(widget, &event);
        }
    });
#endif
    const double layoutMs = timed([] {
#if defined(CHARACTERCREATOR_TOGGLE_BASELINE)
        refreshLayouts();
#else
        refreshLayouts(guardedObjects(QApplication::allWidgets()));
#endif
    });
    const double settleMs = timed([] { settle(); });
    std::printf("{\"qt\":\"%s\",\"widgets\":%d,\"qml_texts\":3600,"
        "\"english_ms\":%.3f,\"chinese_ms\":%.3f,\"catalog_ms\":%.3f,"
        "\"engines_ms\":%.3f,\"quick_scan_ms\":%.3f,\"font_events_ms\":%.3f,"
        "\"layout_ms\":%.3f,\"settle_ms\":%.3f}\n", qVersion(),
        QApplication::allWidgets().size(), median(englishTimes), median(chineseTimes),
        catalogMs, engineMs, scanMs, fontMs, layoutMs, settleMs);
    return 0;
}
