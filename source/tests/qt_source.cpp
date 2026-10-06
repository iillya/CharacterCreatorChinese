#include <cstdio>
#include <QtGui/QGuiApplication>
#include <QtCore/QTranslator>
#include <QtCore/QTemporaryDir>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>
#include "../qt_source_catalog.h"

class EnglishTranslator final : public QTranslator {
public:
    bool isEmpty() const override { return false; }
    QString translate(const char* context, const char* source,
                      const char* = nullptr, int = -1) const override {
        return QByteArray(context) == "SmartGallery" &&
               QByteArray(source) == "[CM2Plugin]Template Tab"
            ? QStringLiteral("Template") : QString();
    }
};

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if (argc != 2) return 1;
    QtSourceCatalog catalog;
    if (!catalog.loadDictionary(QString::fromLocal8Bit(argv[1]))) return 2;
    const QString reviewed = QString::fromUtf8("\xe9\xa2\x84\xe8\xae\xbe");
    if (catalog.lookup("SmartGallery", "[CM2Plugin]Template Tab") != reviewed)
        return 3;

    QTemporaryDir temporary;
    if (!temporary.isValid()) return 4;
    const QString malformedPath = temporary.filePath(QStringLiteral("catalog.json"));
    const char* malformedCatalogs[] = {
        "{",
        R"({"schema":"other","contexts":{"SmartGallery":{"label":"value"}}})",
        R"({"schema":"sp-qt-source-v1","contexts":{"empty":{},"wrong":42}})",
        R"({"schema":"sp-qt-source-v1","contexts":{"":{"label":"value"},"blank":{"label":"  ","":"value"}}})"
    };
    for (const char* data : malformedCatalogs) {
        QFile file(malformedPath);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) < 0) return 5;
        file.close();
        if (catalog.loadDictionary(malformedPath) || catalog.isEmpty() ||
            catalog.lookup("SmartGallery", "[CM2Plugin]Template Tab") != reviewed)
            return 6;
    }

    // User override dictionaries must not erase unrelated shipped entries.
    QFile overrideFile(temporary.filePath(QStringLiteral("override.json")));
    if (!overrideFile.open(QIODevice::WriteOnly)) return 11;
    overrideFile.write(R"({"schema":"sp-qt-source-v1","contexts":{"SmartGallery":{"[CM2Plugin]Template Tab":"override","extra":"extra display"},"Additional":{"count":"%n items"}}})");
    overrideFile.close();
    if (!catalog.loadDictionary(overrideFile.fileName()) ||
        catalog.lookup("SmartGallery", "[CM2Plugin]Template Tab") != QLatin1String("override") ||
        catalog.lookup("Additional", "count", 3) != QLatin1String("3 items")) return 12;
    if (!catalog.loadDictionary(QString::fromLocal8Bit(argv[1])) ||
        catalog.lookup("SmartGallery", "[CM2Plugin]Template Tab") != reviewed ||
        catalog.lookup("SmartGallery", "extra") != QLatin1String("extra display") ||
        catalog.lookup("Additional", "count", 8) != QLatin1String("8 items")) return 13;

    EnglishTranslator hostCatalog;
    QCoreApplication::installTranslator(&hostCatalog);
    if (QCoreApplication::translate("SmartGallery", "[CM2Plugin]Template Tab") !=
        QStringLiteral("Template")) return 7;
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQml 2.0\nQtObject { property string label: "
                      "qsTr(\"[CM2Plugin]Template Tab\") }",
                      QUrl(QStringLiteral("file:///SmartGallery.qml")));
    QObject* object = component.create();
    if (!object) {
        std::fprintf(stderr, "%s\n", qPrintable(component.errorString()));
        return 8;
    }
    if (object->property("label").toString() != QStringLiteral("Template"))
        return 9;
    engine.retranslate();
    if (object->property("label").toString() != QStringLiteral("Template") ||
        QCoreApplication::translate("SmartGallery", "[CM2Plugin]Template Tab") !=
            QStringLiteral("Template")) return 10;
    delete object;
    std::puts("PASS: reviewed catalog lookup remains separate from host tr() and QML");
    return 0;
}
