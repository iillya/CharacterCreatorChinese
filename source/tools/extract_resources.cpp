// Read-only Qt resource extraction for dictionary review. Never loads host code.
#include <QtCore/QCoreApplication>
#include <QtCore/QResource>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <iostream>
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc != 3) return 2;
    const QString source = QString::fromLocal8Bit(argv[1]);
    const QString output = QDir(QString::fromLocal8Bit(argv[2])).absolutePath();
    QDir().mkpath(output);
    QJsonArray manifest, errors;
    QDirIterator packs(source, {"*.rcc"}, QDir::Files, QDirIterator::Subdirectories);
    while (packs.hasNext()) {
        const QString pack = packs.next();
        const QString mount = QStringLiteral("/cc_extract");
        if (!QResource::registerResource(pack, mount)) { errors.append(pack); continue; }
        const QString stem = QDir(source).relativeFilePath(pack);
        QDirIterator files(":" + mount, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            const QString file = files.next();
            const QString relative = file.mid(mount.size() + 2);
            const QString suffix = QFileInfo(file).suffix().toLower();
            QJsonObject record{{"pack", stem}, {"resource", relative}};
            if (QStringList{"ui", "xml", "qm", "ts", "json", "txt", "qml"}.contains(suffix)) {
                const QString target = QDir::cleanPath(output + "/" + stem + "/" + relative);
                if (!target.startsWith(output + "/")) return 3;
                QDir().mkpath(QFileInfo(target).absolutePath());
                QFile input(file), result(target);
                if (!input.open(QIODevice::ReadOnly) || !result.open(QIODevice::WriteOnly)) return 4;
                const QByteArray data = input.readAll();
                if (result.write(data) != data.size()) return 5;
                record.insert("saved", target);
            }
            manifest.append(record);
        }
        QResource::unregisterResource(pack, mount);
    }
    QFile report(output + "/manifest.json");
    if (!report.open(QIODevice::WriteOnly)) return 6;
    report.write(QJsonDocument(QJsonObject{{"files",manifest},{"failed_packs",errors}}).toJson());
    std::cout << "Resources: " << manifest.size() << "; failed packs: " << errors.size() << '\n';
    return errors.isEmpty() ? 0 : 1;
}
