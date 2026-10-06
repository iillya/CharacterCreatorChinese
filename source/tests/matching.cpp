#include "../hook.cpp"
#include <QtCore/QElapsedTimer>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>
#include <iostream>

static bool check(bool value, const char* name) {
    std::cout << name << (value ? " PASS\n" : " FAIL\n");
    return value;
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    g_guiThreadId.store(GetCurrentThreadId());
    if (argc != 2) return 2;
    bool passed = true;
    CharacterCreatorMatching::Catalog catalog;
    catalog.add(QStringLiteral("Clustered_Up"), QStringLiteral("簇状上睫毛"));
    catalog.add(QStringLiteral("Clustered_Low"), QStringLiteral("簇状下睫毛"));
    catalog.add(QStringLiteral("Enable surface smoothing"), QStringLiteral("启用表面平滑"));
    catalog.add(QStringLiteral("Maximum surface width 12"), QStringLiteral("最大表面宽度 12"));
    catalog.add(QStringLiteral("Detailed surface variation"), QStringLiteral("详细表面变体"));
    catalog.add(QStringLiteral("HD Teeth"), QStringLiteral("HD 牙齿"));
    catalog.add(QStringLiteral("Detailed upper eyelash component"), QStringLiteral("上睫毛组件"));
    catalog.add(QStringLiteral("Detailed high quality component"), QStringLiteral("高质量组件"));
    catalog.finalize();
    auto equivalent = catalog.equivalent(QStringLiteral("CLUSTERED-UP"));
    passed &= check(equivalent.decided && equivalent.translation == QStringLiteral("簇状上睫毛") &&
        catalog.equivalent(QStringLiteral("ＨＤ　Ｔｅｅｔｈ")).translation == QStringLiteral("HD 牙齿"),
        "case separators and full-width letters");
    passed &= check(catalog.fuzzy(QStringLiteral("Clusterred_Up")) == QStringLiteral("簇状上睫毛"),
        "guarded resource typo");
    // 1 edit in 10 characters scores exactly 90%, so must be rejected.
    CharacterCreatorMatching::Catalog boundary;
    boundary.add(QStringLiteral("abcdefghij"), QStringLiteral("边界"));
    boundary.finalize();
    passed &= check(boundary.fuzzy(QStringLiteral("abcdefghiX")).isEmpty(), "strict threshold boundary");
    CharacterCreatorMatching::Catalog longest;
    const QString longestSource(192, QLatin1Char('a'));
    longest.add(longestSource, QStringLiteral("最长合法名称"));
    longest.finalize();
    QString longestTypo = longestSource;
    longestTypo[191] = QLatin1Char('b');
    passed &= check(longest.fuzzy(longestTypo) == QStringLiteral("最长合法名称") &&
        longest.fuzzy(longestSource + QLatin1Char('a')).isEmpty(),
        "maximum fixed-row length and overflow rejection");
    passed &= check(catalog.fuzzy(QStringLiteral("Disable surface smoothing")).isEmpty() &&
        catalog.fuzzy(QStringLiteral("Enable surface smoothing not")).isEmpty() &&
        catalog.fuzzy(QStringLiteral("Maximum surface width 13")).isEmpty() &&
        catalog.fuzzy(QStringLiteral("Maximum surface width -12")).isEmpty() &&
        catalog.fuzzy(QStringLiteral("Detailed lower eyelash component")).isEmpty() &&
        catalog.fuzzy(QStringLiteral("Detailed low quality component")).isEmpty(),
        "critical words numbers and signs");
    passed &= check(catalog.fuzzy(QStringLiteral("C:/Clusterred_Up")).isEmpty() &&
        catalog.fuzzy(QStringLiteral("Clusterred_Up.rlEyelashElement")).isEmpty() &&
        catalog.fuzzy(QStringLiteral("<b>Clusterred_Up</b>")).isEmpty() &&
        catalog.fuzzy(QStringLiteral("%1 Clusterred_Up")).isEmpty() &&
        catalog.fuzzy(QStringLiteral("x + Clusterred_Up")).isEmpty() &&
        catalog.fuzzy(QString(193, QLatin1Char('a'))).isEmpty(), "paths markup expressions and length");

    CharacterCreatorMatching::Catalog collision;
    collision.add(QStringLiteral("Test-Resource"), QStringLiteral("译文甲"));
    collision.add(QStringLiteral("Test_Resource"), QStringLiteral("译文乙"));
    collision.finalize();
    equivalent = collision.equivalent(QStringLiteral("Test Resource"));
    passed &= check(equivalent.decided && equivalent.translation.isEmpty(), "ambiguous alias blocks fallback");
    CharacterCreatorMatching::Catalog nearCatalog;
    nearCatalog.add(QStringLiteral("Detailed surface variatioa"), QStringLiteral("译文甲"));
    nearCatalog.add(QStringLiteral("Detailed surface variatiob"), QStringLiteral("译文乙"));
    nearCatalog.finalize();
    passed &= check(nearCatalog.fuzzy(QStringLiteral("Detailed surface variation")).isEmpty(), "different translations need margin");
    nearCatalog.clear();
    nearCatalog.add(QStringLiteral("Detailed surface variatioa"), QStringLiteral("同一译文"));
    nearCatalog.add(QStringLiteral("Detailed surface variatiob"), QStringLiteral("同一译文"));
    nearCatalog.finalize();
    passed &= check(nearCatalog.fuzzy(QStringLiteral("Detailed surface variation")) == QStringLiteral("同一译文"),
        "same translation candidates cooperate");
    nearCatalog.options.enabled = false;
    passed &= check(nearCatalog.fuzzy(QStringLiteral("Detailed surface variation")).isEmpty(), "disabled fuzzy mode");

    g_plugInDir = QString::fromLocal8Bit(argv[1]);
    QElapsedTimer timer;
    timer.start();
    loadDictionaries();
    const double loadMs = timer.nsecsElapsed() / 1000000.0;
    const size_t catalogEntries = g_translations.size();
    passed &= check(translated(QStringLiteral("Bushy_Up")) == QStringLiteral("浓密上睫毛") &&
        translated(QStringLiteral("Clusterred_Up")) == QStringLiteral("簇状上睫毛") &&
        translated(QStringLiteral("CLUSTERED-UP")) == QStringLiteral("簇状上睫毛") &&
        translated(QStringLiteral("My_Project_01.ccProject")).isEmpty(), "merged real catalog lookup");
    g_enabled = false;
    passed &= check(translated(QStringLiteral("Clusterred_Up")).isEmpty(), "English mode bypasses cached fuzzy result");
    g_enabled = true;
    auto& cache = translationCache().lookup;
    cache.clear();
    cacheResult(cache, QStringLiteral("Clusterred_Up"), QStringLiteral("过期缓存"));
    loadDictionaries();
    passed &= check(translated(QStringLiteral("Clusterred_Up")) == QStringLiteral("簇状上睫毛"), "dictionary reload clears stale cache");

    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQuick 2.12\nItem { property string source: \"Clusterred_Up\"; "
        "Text { objectName: \"label\"; text: parent.source } }", QUrl());
    auto* root = qobject_cast<QQuickItem*>(component.create());
    bool quickSource = root != nullptr;
    if (root) {
        QObject* label = root->findChild<QObject*>(QStringLiteral("label"));
        quickSource = label && label->property("text").toString() ==
            QStringLiteral("Clusterred_Up");
        g_enabled = false;
        quickSource = quickSource && label->property("text").toString() ==
            QStringLiteral("Clusterred_Up");
        g_enabled = true;
        root->setProperty("source", QStringLiteral("Bushy_Up"));
        quickSource = quickSource && label->property("text").toString() ==
            QStringLiteral("Bushy_Up");
        delete root;
    }
    passed &= check(quickSource, "Qt Quick model binding retains source text");
    g_translations["Disable surface smoothing"] = QStringLiteral("禁用表面平滑").toUtf8().toStdString();
    g_translations["Disable surface smoothing extra"] = QStringLiteral("禁用额外表面平滑").toUtf8().toStdString();
    g_matching.add(QStringLiteral("Disable surface smoothing"), QStringLiteral("禁用表面平滑"));
    g_matching.add(QStringLiteral("Disable surface smoothing extra"), QStringLiteral("禁用额外表面平滑"));
    g_matching.finalize();
    g_sortedKeys.emplace_back("disable surface smoothing", "Disable surface smoothing");
    g_sortedKeys.emplace_back("disable surface smoothing extra", "Disable surface smoothing extra");
    std::sort(g_sortedKeys.begin(), g_sortedKeys.end());
    g_dictionaryGeneration.fetch_add(1);
    passed &= check(!translated(QStringLiteral("Disable surface smoothin")).isEmpty() &&
        translatePaint(nullptr, QStringLiteral("Disable surface smoothin…")).isEmpty(),
        "clipped label cannot bypass ambiguous prefix guard");

    timer.restart();
    for (int i = 0; i < 1000; ++i) {
        cache.clear();
        translated(QStringLiteral("Clusterred_Up"));
        translated(QStringLiteral("Unknown panel term"));
    }
    const double coldUs = timer.nsecsElapsed() / 1000.0 / 2000;
    timer.restart();
    for (int i = 0; i < 10000; ++i) {
        translated(QStringLiteral("Clusterred_Up"));
        translated(QStringLiteral("Unknown panel term"));
    }
    const double warmMs = timer.nsecsElapsed() / 1000000.0;
    std::cout << "Qt " << qVersion() << ", entries " << catalogEntries
        << ", load " << loadMs << " ms, cold lookup " << coldUs
        << " us, cached 20000 lookups " << warmMs << " ms\n";
    return passed ? 0 : 1;
}
