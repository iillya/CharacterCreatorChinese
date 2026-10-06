#if defined(CHARACTERCREATOR_AUDIT_BASELINE)
#include "../../build/release-audit/hook_before.cpp"
#elif defined(CHARACTERCREATOR_PERF_BASELINE)
#include "../../build/performance/hook_before.cpp"
#else
#include "../hook.cpp"
#endif
#include <QtCore/QElapsedTimer>
#include <QtQml/QQmlComponent>
#include <QtQuick/QQuickView>
#include <cstdio>
#include <memory>
#include <psapi.h>

static SIZE_T privateBytes() {
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb = sizeof(counters);
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(),
        reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters))) return 0;
    return counters.PrivateUsage;
}

template <typename F>
static double medianMs(F task, int iterations) {
    std::vector<double> samples;
    for (int sample=0; sample<7; ++sample) {
        QElapsedTimer timer;
        timer.start();
        for (int i=0; i<iterations; ++i) task();
        samples.push_back(timer.nsecsElapsed()/1000000.0/iterations);
    }
    std::sort(samples.begin(),samples.end());
    return samples[samples.size()/2];
}
int main(int argc,char** argv) {
    QApplication app(argc,argv);
#if !defined(CHARACTERCREATOR_AUDIT_BASELINE) && !defined(CHARACTERCREATOR_PERF_BASELINE)
    g_guiThreadId.store(GetCurrentThreadId());
#endif
    if (argc!=2) return 2;
    g_plugInDir=QString::fromLocal8Bit(argv[1]);
    const SIZE_T beforeDictionary = privateBytes();
    QElapsedTimer loadTimer;
    loadTimer.start();
    loadDictionaries();
    const double loadMs = loadTimer.nsecsElapsed() / 1000000.0;
    const SIZE_T afterDictionary = privateBytes();
    app.installEventFilter(new TranslatorFilter(&app));
#if defined(CHARACTERCREATOR_AUDIT_BASELINE) || defined(CHARACTERCREATOR_PERF_BASELINE)
    installQuickTextObserver(&app);
#else
    g_quickDisplays = new CharacterCreatorQuickDisplay::Manager(translatedQuickText, &app);
#endif
    installDrawTextHooks();
#if defined(CHARACTERCREATOR_AUDIT_BASELINE) || defined(CHARACTERCREATOR_PERF_BASELINE)
    installFontMeasurementHooks();
#else
    WidgetDisplayMetrics::install([](const QString& text) {
        return hasLayoutPadding(text) ? QString() : translated(text);
    });
#endif
    std::vector<std::unique_ptr<QQuickView>> views;
    QPointer<QQuickItem> branch;
    for (int i=0; i<12; ++i) {
        auto view=std::make_unique<QQuickView>();
        QQmlComponent component(view->engine());
        component.setData("import QtQuick 2.12\nItem { width:600; height:900; "
            "Repeater { model:300; Text { text:\"Stylized\" } } "
            "Item { objectName:\"branch\"; Text { text:\"Template\" } } }",QUrl());
        auto* root=qobject_cast<QQuickItem*>(component.create());
        if (!root) return 3;
        view->setContent(QUrl(),&component,root);
        branch=root->findChild<QQuickItem*>(QStringLiteral("branch"));
        views.push_back(std::move(view));
    }
#if defined(CHARACTERCREATOR_AUDIT_BASELINE) || defined(CHARACTERCREATOR_PERF_BASELINE)
    refreshQuickText();
#else
    scanQuickDisplays();
    if (!g_quickDisplays || g_quickDisplays->count() != 3612) return 4;
#endif
    app.processEvents();
    app.processEvents();
    const SIZE_T afterViews = privateBytes();
    const double quick=medianMs([&] {
        auto* child=new QQuickItem(branch);
        app.processEvents();
        delete child;
    },40);
    const double modules=medianMs([] {
#ifdef CHARACTERCREATOR_PERF_BASELINE
        patchDrawTextModules();
        patchFontModules();
#elif defined(CHARACTERCREATOR_AUDIT_BASELINE)
        patchLoadedModuleImports(true, true);
#else
        patchLoadedModuleImports();
#endif
    },10);
    const double lookup=medianMs([] {
        for (int i=0;i<10000;++i) {
            translated(QStringLiteral("Stylized"));
            translated(QStringLiteral("Unknown panel term"));
        }
    },10);
    std::printf("{\"qt\":\"%s\",\"quick_increment_ms\":%.6f,\"module_refresh_ms\":%.6f,"
        "\"lookup_20000_ms\":%.6f,\"dictionary_load_ms\":%.6f,"
        "\"dictionary_private_bytes\":%lld,\"views_private_bytes\":%lld}\n",
        qVersion(),quick,modules,lookup,loadMs,
        static_cast<long long>(afterDictionary) - static_cast<long long>(beforeDictionary),
        static_cast<long long>(afterViews) - static_cast<long long>(afterDictionary));
    return 0;
}
