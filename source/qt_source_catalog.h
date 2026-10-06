#pragma once

#include <utility>

#include <QtCore/QByteArray>
#include <QtCore/QFile>
#include <QtCore/QHash>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// Read-only lookup for reviewed Qt catalog IDs. This object is intentionally
// not a QTranslator and must never change the host's tr() results.
class QtSourceCatalog final {
public:
    bool loadDictionary(const QString& path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return false;
        QJsonParseError error{};
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
        if (error.error != QJsonParseError::NoError || !document.isObject()) return false;
        const QJsonObject root = document.object();
        if (root.value(QLatin1String("schema")).toString() !=
            QLatin1String("sp-qt-source-v1")) return false;
        const QJsonObject contexts = root.value(QLatin1String("contexts")).toObject();
        if (contexts.isEmpty()) return false;

        QHash<QByteArray, QHash<QByteArray, QString>> parsed;
        for (auto context = contexts.constBegin(); context != contexts.constEnd(); ++context) {
            if (context.key().isEmpty() || !context.value().isObject()) continue;
            const QJsonObject sources = context.value().toObject();
            QHash<QByteArray, QString> values;
            for (auto source = sources.constBegin(); source != sources.constEnd(); ++source) {
                const QString value = source.value().toString();
                if (!source.key().isEmpty() && !value.trimmed().isEmpty())
                    values.insert(source.key().toUtf8(), value);
            }
            if (!values.isEmpty()) parsed.insert(context.key().toUtf8(), std::move(values));
        }
        if (parsed.isEmpty()) return false;
        // Match the ordinary dictionary rule: later files override individual
        // entries, not whole contexts or the previously loaded catalog.
        for (auto context = parsed.constBegin(); context != parsed.constEnd(); ++context) {
            auto& target = translations_[context.key()];
            for (auto source = context->constBegin(); source != context->constEnd(); ++source)
                target.insert(source.key(), source.value());
        }
        return true;
    }

    bool isEmpty() const { return translations_.isEmpty(); }

    QString lookup(const char* context, const char* sourceText, int n = -1) const {
        if (!context || !sourceText) return {};
        const auto group = translations_.constFind(QByteArray(context));
        if (group == translations_.constEnd()) return {};
        const auto found = group->constFind(QByteArray(sourceText));
        if (found == group->constEnd()) return {};
        QString result = *found;
        if (n >= 0) result.replace(QLatin1String("%n"), QString::number(n));
        return result;
    }

private:
    QHash<QByteArray, QHash<QByteArray, QString>> translations_;
};
