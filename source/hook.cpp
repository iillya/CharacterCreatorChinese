// ============================================================================
//  Character Creator Chinese Localizer - Translation Engine (Hook DLL)
// ============================================================================
//  Architecture mirrors the Substance 3D Painter/Designer localizer, adapted
//  to run standalone because CharacterCreator exposes no Python plug-in API:
//
//  Dictionaries  sp-translation-v1 JSON in <plug-in>/translations/*_zh.json,
//                loaded sorted & merged (later files win).
//  Lookup        1. global exact  2. fuzzy match.
//  DisplayLayer  QProxyStyle (drawItemText / itemTextRect) for every style-drawn
//                control (buttons, checkboxes, menus, group-box titles, tab
//                bars, combo buttons, headers). Uses only Qt's public virtual
//                API -- no mangled symbols, no hand-written x64 sret ABI -- so
//                it follows the Qt 5 public style API.
//  ItemViewLayer QStyledItemDelegate::displayText for list/tree/table.
//  PaintLayer    QPainter::drawText IAT hook for QLabel + custom-painted text.
//                All 8 overloads return void, so the hook is ABI-safe; it never
//                double-translates because it skips strings already containing CJK.
//  Layout       QProxyStyle plus Qt Widgets-local font measurement imports.
//  Qt Quick     Native Text display copies retain host text and data bindings.
//  Data model   Never rewritten; display-only changes may include metrics and caches.
//  Controls      F12 enable/disable by default; Shift+` captures untranslated text.
//
//  Delivery      launcher.cpp starts CharacterCreator.exe SUSPENDED, injects
//                this DLL, then resumes. Original program/resource files stay intact.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "hook_lifecycle.h"
#include "version.h"
#include "qt_compatibility.h"
#include "translation_matching.h"
#include "hotkey_settings.h"
#include "quick_display.h"
#include "qt_source_catalog.h"
#include "widget_display_metrics.h"
#include "ui_paint_boundary.h"
#include <shlobj.h>
#include <tlhelp32.h>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <utility>
#include <functional>
#include <atomic>
#include <typeinfo>

#include <QtCore/QCoreApplication>
#include <QtCore/QCache>
#include <QtCore/QMetaObject>
#include <QtCore/QString>
#include <QtCore/QVariant>
#include <QtCore/QLocale>
#include <QtCore/QTimer>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QSaveFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonParseError>
#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtCore/QScopedValueRollback>
#include <QtCore/QRegularExpression>
#include <QtCore/QModelIndex>
#include <QtCore/QAbstractItemModel>
#include <QtWidgets/QAction>
#include <QtGui/QPainter>
#include <QtGui/QColor>
#include <QtGui/QFontMetrics>
#include <QtGui/QTextOption>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QStyledItemDelegate>
#include <QtWidgets/QProxyStyle>
#include <QtWidgets/QStyleFactory>
#include <QtWidgets/QStyleOption>
#include <QtWidgets/QLabel>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QComboBox>
#include <QtCore/QIdentityProxyModel>
#include <QtWidgets/QItemDelegate>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QPushButton>
#include <QtGui/QDesktopServices>
#include <QtGui/QGuiApplication>
#include <QtCore/QUrl>
#include <QtQuick/QQuickWindow>
#include <QtQuick/QQuickItem>
#include <QtQuickWidgets/QQuickWidget>

// ---------------------------------------------------------------------------
// Version / identity
// ---------------------------------------------------------------------------
extern "C" __declspec(dllexport) int __cdecl cc_localizer_api_version() { return 1; }
extern "C" __declspec(dllexport) const char* __cdecl cc_localizer_version() {
    return CHARACTERCREATOR_CHINESE_VERSION;
}

static const wchar_t* kGuiModule = L"Qt5Gui.dll";
static const wchar_t* kCoreModule = L"Qt5Core.dll";
static const wchar_t* kHookDllPrefix = L"CharacterCreatorChineseHook";

// ---------------------------------------------------------------------------
// Global state
// ---------------------------------------------------------------------------
static std::atomic<bool> g_enabled{true};
static int       g_toggleKey        = Qt::Key_F12;    // 中/英 toggle hotkey (default F12)
static bool      g_hotkeyDlgOpen    = false;         // while the rebind dialog is up
static QString   g_plugInDir;
static HMODULE   g_selfModule       = nullptr;
static bool      g_hooksInstalled   = false;
static QPointer<QMenuBar> g_hoverBar;
static QString g_hoverLabel;
// Checking QThread::currentThread() can adopt an otherwise native host worker.
// Reject non-GUI hook calls before touching Qt thread state or widget objects.
static std::atomic<DWORD> g_guiThreadId{0};
static bool onGuiThread() {
    return GetCurrentThreadId() == g_guiThreadId.load(std::memory_order_relaxed);
}

static std::unordered_map<std::string, std::string> g_translations;       // global
static QHash<QString, QString> g_resourceTranslations;
static QtSourceCatalog g_qtSourceCatalog;
static CharacterCreatorMatching::Catalog g_matching;
// Lower-cased dictionary keys sorted for O(log N) elided-text lookups.
static std::vector<std::pair<std::string, std::string>> g_sortedKeys;     // lowercased -> original
// Cache complete results, including misses, in Qt's native string format.
// Cost includes UTF-16 payload plus an allowance for entry metadata. QCache
// evicts least recently used entries; dynamic scene text cannot grow it forever.
static constexpr int kLookupCacheCost = 1024 * 1024;
static constexpr int kElidedCacheCost = 256 * 1024;
static constexpr int kCacheEntryOverhead = 128;
static constexpr int kMaxCachedTextLength = 1024;
static std::atomic<unsigned> g_dictionaryGeneration{0};
struct TranslationCache {
    unsigned generation = 0;
    QCache<QString, QString> lookup{kLookupCacheCost};
    QCache<QString, QString> elided{kElidedCacheCost};
};
static TranslationCache& translationCache() {
    static thread_local TranslationCache cache;
    const unsigned generation = g_dictionaryGeneration.load(std::memory_order_acquire);
    if (cache.generation != generation) {
        cache.lookup.clear();
        cache.elided.clear();
        cache.generation = generation;
    }
    return cache;
}
static void cacheResult(QCache<QString, QString>& cache,
                        const QString& source, const QString& result) {
    if (source.size() > kMaxCachedTextLength || result.size() > kMaxCachedTextLength) return;
    // Own compact strings: a small QString may share a much larger allocation
    // after chopping/slicing, or may reference caller-owned fromRawData memory.
    QString key(source.constData(), source.size());
    auto* value = new QString(result.constData(), result.size());
    cache.insert(key, value, (source.size() + result.size()) * 2 + kCacheEntryOverhead);
}

static bool containsCjk(const QString& text);
static void installAuthorLink();
using WidgetSnapshot = std::vector<QPointer<QWidget>>;
static void repaintAll(const WidgetSnapshot& widgets);
static void refreshLayouts(const WidgetSnapshot& widgets);
static void patchLoadedModuleImports();

static void queueModuleHookRefresh() {
    static bool queued = false;
    if (queued || QCoreApplication::closingDown()) return;
    queued = true;
    // Plugin DLLs may load after startup. A short, event-triggered batch avoids
    // scanning the process once for every control in a newly opened panel.
    QTimer::singleShot(100, QApplication::instance(), [] {
        queued = false;
        patchLoadedModuleImports();
    });
}

// Host callbacks may close other controls while we send language/layout events.
// Hold weak references before the first callback instead of keeping raw lists.
template <typename T>
static std::vector<QPointer<T>> guardedObjects(const QList<T*>& objects) {
    std::vector<QPointer<T>> result;
    result.reserve(static_cast<size_t>(objects.size()));
    for (T* object : objects) result.emplace_back(object);
    return result;
}
static void captureUntranslated();

// ---------------------------------------------------------------------------
// Paths / logging
// ---------------------------------------------------------------------------
static std::wstring SelfDirW() {
    std::vector<wchar_t> buf(1024);
    while (buf.size() <= 32768) {
        DWORD n = GetModuleFileNameW(g_selfModule, buf.data(),
                                     static_cast<DWORD>(buf.size()));
        if (!n) return L"";
        if (n < buf.size() - 1) {
            std::wstring path(buf.data(), n);
            size_t slash = path.find_last_of(L"\\/");
            return slash == std::wstring::npos ? L"" : path.substr(0, slash);
        }
        buf.resize(buf.size() * 2);
    }
    return L"";
}

static void loadDictionaries() {
    g_translations.clear();
    g_resourceTranslations.clear();
    g_qtSourceCatalog = QtSourceCatalog();
    g_matching.clear();
    g_sortedKeys.clear();
    // Loading is a startup/idle operation, never concurrent with lookups.
    // Invalidate every thread's cache lazily, including when the folder is gone.
    g_dictionaryGeneration.fetch_add(1, std::memory_order_release);
    QDir dir(g_plugInDir + "/translations");
    if (!dir.exists()) return;
    QStringList files = dir.entryList({"*_zh.json"}, QDir::Files, QDir::Name);
    for (const QString& name : files) {
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::ReadOnly)) continue;
        QJsonParseError error{};
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
        if (error.error != QJsonParseError::NoError || !document.isObject()) continue;
        if (document.object().value(QLatin1String("schema")).toString() ==
            QLatin1String("sp-qt-source-v1")) {
            g_qtSourceCatalog.loadDictionary(dir.filePath(name));
            continue;
        }
        const auto resources = document.object().value(QLatin1String("resource_translations")).toObject();
        for (auto it = resources.constBegin(); it != resources.constEnd(); ++it) {
            if (!it.key().trimmed().isEmpty() && !it.value().toString().trimmed().isEmpty())
                g_resourceTranslations.insert(it.key(), it.value().toString());
        }
        const QJsonObject map = document.object()
                                    .value(QLatin1String("translations"))
                                    .toObject();
        for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
            if (!it.value().isString()) continue;
            const QString value = it.value().toString();
            if (it.key().trimmed().isEmpty() || value.trimmed().isEmpty()) continue;
            const std::string key = it.key().toUtf8().toStdString();
            g_translations[key] = value.toUtf8().toStdString();
        }
    }
    // Equivalent names and typo candidates use Houdini's guarded catalog.
    // Build once after merging all dictionaries so overrides remain exact.
    for (const auto& kv : g_translations) {
        g_matching.add(QString::fromUtf8(kv.first.c_str()),
                       QString::fromUtf8(kv.second.c_str()));
    }
    g_matching.finalize();
    // Build the sorted, lower-cased key table for O(log N) elided-text lookups.
    g_sortedKeys.reserve(g_translations.size());
    for (const auto& kv : g_translations) {
        std::string low = kv.first;
        for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        g_sortedKeys.emplace_back(std::move(low), kv.first);
    }
    std::sort(g_sortedKeys.begin(), g_sortedKeys.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
}

// ---------------------------------------------------------------------------
// Display lookup: exact dictionary entries, known dynamic messages, then the
// equivalent-name and bounded typo matcher shared with the Houdini localizer.
// ---------------------------------------------------------------------------
static bool containsCjk(const QString& text) {
    for (QChar ch : text) {
        const ushort u = ch.unicode();
        if ((u >= 0x3400 && u <= 0x9FFF) || (u >= 0xF900 && u <= 0xFAFF))
            return true;
    }
    return false;
}

// JSON-string escape for a UTF-8 key/value (quotes, backslash, control chars).
static std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    const char* hex = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(hex[(c >> 4) & 0xF]);
                    out.push_back(hex[c & 0xF]);
                } else {
                    out.push_back((char)c);
                }
        }
    }
    return out;
}

// Plain display-layer lookup: exact first, then fuzzy.
static QString dictionaryExact(const QString& key) {
    const auto found = g_translations.find(key.toUtf8().toStdString());
    return found == g_translations.end() ? QString() : QString::fromUtf8(found->second.c_str());
}

static QString translatedUncached(const QString& raw) {
    QString key = raw.trimmed();
    if (key.isEmpty()) return {};

    const QString exact = dictionaryExact(key);
    if (!exact.isEmpty()) return exact;
    if (containsCjk(key)) return {};

    // Content-manager counts are assembled at runtime, outside qsTr(). Match
    // complete, known UI messages; never substitute fragments in asset names.
    if (key.startsWith(QLatin1String("Total"))) {
        static const QRegularExpression count(QStringLiteral("^Total\\s*:\\s*([0-9]+)$"));
        const auto match = count.match(key);
        if (match.hasMatch()) return QStringLiteral("总计：%1").arg(match.captured(1));
    }
    if (key.startsWith(QLatin1String("Item tally"))) {
        static const QRegularExpression tally(QStringLiteral(
            "^Item tally\\s*:\\s*([0-9]+) packs? and ([0-9]+) items?\\.?$"));
        const auto match = tally.match(key);
        if (match.hasMatch()) return QStringLiteral("共 %1 个内容包，%2 个资源。").arg(
            match.captured(1), match.captured(2));
    }
    if (key.startsWith(QLatin1String("VRam Consumption (MB):"))) {
        static const QRegularExpression memory(QStringLiteral(
            "^VRam Consumption \\(MB\\):\\s*([0-9]+(?:\\.[0-9]+)?) MB$"));
        const auto match = memory.match(key);
        if (match.hasMatch()) return QStringLiteral("显存占用（MB）：%1 MB").arg(match.captured(1));
    }
    if (key.startsWith(QLatin1String("Sign Out (")) && key.endsWith(QLatin1Char(')')))
        return QStringLiteral("退出登录 ") + key.mid(9);

    // mnemonic / state suffix handling
    QString stateSuffix;
    const bool hasSuffix = key.endsWith(QLatin1Char('*'));
    const bool hasMnemonic = key.contains(QLatin1Char('&'));
    if (hasSuffix) { key.chop(1); key = key.trimmed(); stateSuffix = "*"; }
    if (hasMnemonic) key.remove(QLatin1Char('&'));
    if (hasSuffix || hasMnemonic) {
        const QString found = dictionaryExact(key);
        if (!found.isEmpty()) return found + stateSuffix;
    }

    // Keep the existing plain-label ellipsis fallback. Operators and paths
    // are never normalized by deleting their punctuation.
    while (key.endsWith(QChar(0x2026))) key.chop(1);
    while (key.endsWith(QLatin1String("..."))) key.chop(3);
    const auto equivalent = g_matching.equivalent(key);
    if (equivalent.decided)
        return equivalent.translation.isEmpty() ? QString() : equivalent.translation + stateSuffix;
    const QString fuzzy = g_matching.fuzzy(key);
    return fuzzy.isEmpty() ? QString() : fuzzy + stateSuffix;
}

static QString translated(const QString& raw) {
    if (!g_enabled || raw.isEmpty()) return {};
    auto& cache = translationCache().lookup;
    if (const QString* result = cache.object(raw)) return *result;
    const QString result = translatedUncached(raw);
    cacheResult(cache, raw, result);
    return result;
}

static QString translatedQuickText(QQuickItem* item, const QString& source) {
    if (!g_enabled || source.isEmpty() || source.size() > 1200) return {};
    auto* context = QQmlEngine::contextForObject(item);
    const auto resource = g_resourceTranslations.constFind(source.trimmed());
    if (resource != g_resourceTranslations.constEnd()) {
        for (auto* current = context; current; current = current->parentContext()) {
            if (current->baseUrl().path().contains(QLatin1String("/CCContentManager2/qml/")))
                return *resource;
        }
    }
    for (int depth = 0; context && depth < 32; ++depth, context = context->parentContext()) {
        const QByteArray name = QFileInfo(context->baseUrl().path()).completeBaseName().toUtf8();
        const QString target = g_qtSourceCatalog.lookup(name.constData(), source.toUtf8().constData());
        if (!target.isEmpty()) return target;
    }
    // Preserve the existing rich-text policy: only reviewed complete entries.
    return source.contains(QLatin1Char('<')) ? dictionaryExact(source) : translated(source);
}

static QPointer<CharacterCreatorQuickDisplay::Manager> g_quickDisplays;
static bool g_scanningQuick = false;

static void scanQuickDisplays() {
    if (!g_quickDisplays || g_scanningQuick || QCoreApplication::closingDown()) return;
    QScopedValueRollback<bool> scanning(g_scanningQuick, true);
    for (const auto& window : guardedObjects(QGuiApplication::allWindows())) {
        if (auto* quick = qobject_cast<QQuickWindow*>(window.data()))
            g_quickDisplays->observe(quick->contentItem());
    }
    for (const auto& widget : guardedObjects(QApplication::allWidgets())) {
        if (auto* quick = qobject_cast<QQuickWidget*>(widget.data()))
            g_quickDisplays->observe(quick->rootObject());
    }
}

static void queueQuickDisplayScan() {
    static bool queued = false;
    if (queued || g_scanningQuick || !g_quickDisplays || QCoreApplication::closingDown()) return;
    queued = true;
    QTimer::singleShot(0, QApplication::instance(), [] {
        queued = false;
        scanQuickDisplays();
    });
}

// ---------------------------------------------------------------------------
// Item-view delegate: display-layer translation for list/tree/table.
// ---------------------------------------------------------------------------
class TranslateDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QString displayText(const QVariant& value, const QLocale& locale) const override {
        QString original = QStyledItemDelegate::displayText(value, locale);
        if (original.isEmpty() || containsCjk(original)) return original;
        QString t = translated(original);
        return t.isEmpty() ? original : t;
    }
};

// Character Creator deliberately pads some RTL push-button labels with dozens
// of spaces to position the icon and visible text as one group. Preserve the
// source measurement; translated labels use a shared display column.
static bool hasLayoutPadding(const QString& text) {
    int trailing = 0;
    for (int i = text.size() - 1; i >= 0 && text.at(i) == QLatin1Char(' '); --i)
        ++trailing;
    return trailing >= 16;
}

// CC's padded RTL action buttons share an icon column at about one third
// of their width. Use the same text column in every section; a name whitelist
// leaves otherwise identical Modify/Avatar/Motion controls center-aligned.
static QRect paddedButtonTextRect(QPainter* painter, const QString& source) {
    if (!painter || !hasLayoutPadding(source)) return {};
    auto* button = dynamic_cast<QPushButton*>(painter->device());
    if (!button || button->layoutDirection() != Qt::RightToLeft) return {};
    QRect rect = button->contentsRect();
    rect.setLeft(rect.left() + rect.width() * 2 / 5);
    return rect;
}

static bool drawPaddedButtonText(QPainter* painter, const QString& source, const QString& result,
                                 QRect* bounds = nullptr) {
    if (result.isEmpty()) return false;
    const QRect rect = paddedButtonTextRect(painter, source);
    if (!rect.isValid()) return false;
    painter->drawText(rect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, result, bounds);
    return true;
}

// ---------------------------------------------------------------------------
// DisplayLayer: QProxyStyle-based painting + sizing translation.
//
// This covers every control whose text is drawn through QStyle (buttons,
// checkboxes, menu items, group-box titles, tab bars, combo buttons, header
// sections, tool buttons). It uses only Qt's public virtual API: no hard-coded
// mangled symbol names and no hand-written x64 sret ABI model, so it is safe
// within the supported Qt 5 family. The widget text is never mutated; translation happens at
// the style boundary. The PaintLayer (drawText IAT) below never double-
// translates because it short-circuits on any string that already contains CJK.
// ---------------------------------------------------------------------------
class ChineseProxyStyle : public QProxyStyle {
public:
    using QProxyStyle::QProxyStyle;

    void drawPrimitive(PrimitiveElement element, const QStyleOption* option,
                       QPainter* painter, const QWidget* widget = nullptr) const override {
        UiPaintBoundary::WidgetPaintScope scope(painter, widget);
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex* option,
                            QPainter* painter, const QWidget* widget = nullptr) const override {
        UiPaintBoundary::WidgetPaintScope scope(painter, widget);
        QProxyStyle::drawComplexControl(control, option, painter, widget);
    }



    QSize sizeFromContents(ContentsType type, const QStyleOption* option,
                           const QSize& contents, const QWidget* widget = nullptr) const override {
        if (type == CT_TabBarTab && !WidgetDisplayMetrics::sizeHooked) {
            if (const auto* tab = qstyleoption_cast<const QStyleOptionTab*>(option)) {
                const QString text = translated(tab->text);
                if (!text.isEmpty()) {
                    QStyleOptionTab display(*tab);
                    display.text = text;
                    const int delta = tab->fontMetrics.size(Qt::TextShowMnemonic, text).width() -
                        tab->fontMetrics.size(Qt::TextShowMnemonic, tab->text).width();
                    QSize measured(contents);
                    const bool vertical = tab->shape == QTabBar::RoundedWest ||
                        tab->shape == QTabBar::RoundedEast || tab->shape == QTabBar::TriangularWest ||
                        tab->shape == QTabBar::TriangularEast;
                    if (vertical) measured.setHeight(qMax(0, measured.height() + delta));
                    else measured.setWidth(qMax(0, measured.width() + delta));
                    return QProxyStyle::sizeFromContents(type, &display, measured, widget);
                }
            }
        }
        return QProxyStyle::sizeFromContents(type, option, contents, widget);
    }



    void drawControl(ControlElement element, const QStyleOption* option,
                     QPainter* painter, const QWidget* widget = nullptr) const override {
        UiPaintBoundary::WidgetPaintScope scope(painter, widget);
        if (!UiPaintBoundary::isDisplayPainter(painter)) {
            QProxyStyle::drawControl(element, option, painter, widget);
            return;
        }
        if (option && element == CE_MenuBarItem) {
            if (const auto* item = qstyleoption_cast<const QStyleOptionMenuItem*>(option)) {
                if (item->text == QStringLiteral("中/英") ||
                    item->text == QStringLiteral("Bilibili 神说要凑数汉化")) {
                    // The host paints a pale selected rectangle around our
                    // dark hover fill. Keep its text layout, but suppress that
                    // second background for these two actions only.
                    QStyleOptionMenuItem copy(*item);
                    copy.state &= ~(State_Selected | State_MouseOver | State_Sunken);
                    QProxyStyle::drawControl(element, &copy, painter, widget);
                    return;
                }
            }
        } else if (option && element == CE_ItemViewItem) {
            if (const auto* item = qstyleoption_cast<const QStyleOptionViewItem*>(option)) {
                const QString tr = translated(item->text);
                if (!tr.isEmpty()) {
                    QStyleOptionViewItem copy(*item);
                    copy.text = tr;
                    QProxyStyle::drawControl(element, &copy, painter, widget);
                    return;
                }
            }
        } else if (option && element == CE_MenuItem) {
            // QComboBox popups use Qt's menu-style delegate instead of the
            // ordinary item-view delegate. Translate its paint option only;
            // the combo model, currentText, index and user data stay original.
            if (const auto* item = qstyleoption_cast<const QStyleOptionMenuItem*>(option)) {
                const QString tr = translated(item->text);
                if (!tr.isEmpty()) {
                    QStyleOptionMenuItem copy(*item);
                    copy.text = tr;
                    QProxyStyle::drawControl(element, &copy, painter, widget);
                    return;
                }
            }
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }

    void drawItemText(QPainter* painter, const QRect& rect, int flags,
                      const QPalette& pal, bool enabled, const QString& text,
                      QPalette::ColorRole textRole = QPalette::NoRole) const override {
        const QString tr = UiPaintBoundary::isDisplayPainter(painter)
            ? translated(text) : QString();
        const QString draw = tr.isEmpty() ? text : tr;
        const QRect buttonRect = tr.isEmpty() ? QRect() : paddedButtonTextRect(painter, text);
        if (!tr.isEmpty() && buttonRect.isValid()) {
            QProxyStyle::drawItemText(painter, buttonRect,
                Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                pal, enabled, draw, textRole);
            return;
        }
        // Plugin menu actions share the attribution blue.
        if (text == QStringLiteral("中/英") ||
            text == QStringLiteral("Bilibili 神说要凑数汉化")) {
            // The base drawItemText() re-selects the pen from the palette, so a
            // setPen() here would be overridden.  Pass a palette whose ButtonText
            // (the role CE_MenuBarItem uses) is blue instead.
            QPalette p = pal;
            const QColor blue(0x66, 0xAA, 0xFF);   // same #66aaff as the old links
            p.setColor(QPalette::WindowText, blue);
            p.setColor(QPalette::ButtonText, blue);
            QProxyStyle::drawItemText(painter, rect, flags, p, enabled, draw, textRole);
            return;
        }
        QProxyStyle::drawItemText(painter, rect, flags, pal, enabled,
                                  draw, textRole);
    }

    QRect itemTextRect(const QFontMetrics& fm, const QRect& r, int flags,
                       bool enabled, const QString& text) const override {
        if (hasLayoutPadding(text))
            return QProxyStyle::itemTextRect(fm, r, flags, enabled, text);
        QString tr = translated(text);
        return QProxyStyle::itemTextRect(fm, r, flags, enabled,
                                         tr.isEmpty() ? text : tr);
    }

};

static bool g_proxyStyleInstalled = false;

static void installProxyStyle() {
    if (g_proxyStyleInstalled || !QApplication::instance()) return;
    // IMPORTANT: never hand QApplication::style() (Qt's globally-owned style) to
    // QProxyStyle -- the proxy would delete it on destruction, and Qt would too,
    // causing a double free. Wrap a *fresh* instance of the same style instead
    // (QProxyStyle takes ownership of the base it is given).
    const QString key = QApplication::style() ? QApplication::style()->objectName()
                                              : QString();
    QStyle* base = QStyleFactory::create(key.isEmpty() ? QStringLiteral("fusion")
                                                       : key);
    // A host-specific style cannot be cloned through QStyleFactory. Keep it
    // intact; painter and measurement hooks still cover its Qt text calls.
    if (!base) return;
    QApplication::setStyle(new ChineseProxyStyle(base));
    g_proxyStyleInstalled = true;
}

// ---------------------------------------------------------------------------
// Item-view delegation: list/tree/table items are translated via the delegate.
// Everything else is translated only at QPainter::drawText call time.
// ---------------------------------------------------------------------------
static void applyWidget(QWidget* w);

static void applyTranslations(const WidgetSnapshot& widgets) {
    if (!g_enabled) return;
    for (const auto& w : widgets)
        applyWidget(w);
}

// ---------------------------------------------------------------------------
// CElidingLabel (Qt Advanced Docking) read-only full-text access.
// Its tooltip retains the full source while QLabel::text() may be elided.
// ---------------------------------------------------------------------------
static bool isElidingLabel(QWidget* w) {
    return w && QString::fromLatin1(w->metaObject()->className()) ==
                    QLatin1String("ads::CElidingLabel");
}

// Full source text for a label, masking Qt Advanced Docking eliding labels.
static QString labelSource(QLabel* lbl) {
    if (!lbl) return {};
    QString t = lbl->text();
    // ads::CElidingLabel keeps the FULL source in the toolTip (set by its own
    // setText) while QLabel::text() holds only the elided fragment drawn
    // (e.g. "Mater…" for "Material").  Reading the toolTip therefore recovers
    // the complete string for dictionary lookup without a by-value call.
    if (isElidingLabel(lbl)) {
        QString tip = lbl->toolTip();
        if (!tip.isEmpty()) return tip;
        return t;
    }
    // 原生控件（普通 QLabel）的 text() 就是完整原文（省略只发生在绘制阶段，
    // 不修改存值），直接返回即可。不再回退到 toolTip。
    return t;
}

// Flip the 中/英 state. Native source properties and QML bindings
// stay intact while the widget display layers refresh. One weak widget snapshot
// covers callbacks that may destroy controls. Newly created controls receive
// the current language through their Show/Polish events and initial layout.
static void toggleTranslation() {
    static bool switching = false;
    if (switching) return;
    QScopedValueRollback<bool> toggleGuard(switching, true);
    g_enabled = !g_enabled;
    if (g_quickDisplays) g_quickDisplays->refresh();
    const auto widgets = guardedObjects(QApplication::allWidgets());
    if (g_enabled) applyTranslations(widgets);
    refreshLayouts(widgets);
    // Refresh cached menu action rects through the style path. We do not
    // replace global font metrics, so host layout queries retain source sizes.
    for (const auto& w : widgets) {
        if (auto* mb = qobject_cast<QMenuBar*>(w)) {
            QEvent ev(QEvent::StyleChange);
            QApplication::sendEvent(mb, &ev);
        }
    }
    const auto tops = guardedObjects(QApplication::topLevelWidgets());
    for (const auto& w : tops) {
        if (!w || !w->isVisible()) continue;
        // Activate display layout where the style supports translated bounds.
        if (QLayout* lay = w->layout()) {
            lay->invalidate();   // clear the "already activated" flag
            lay->activate();     // size children (and the menu bar) right now
        }
        // Keep the user's window geometry. Layout invalidation is sufficient.
    }
    repaintAll(widgets);
}

class ComboPaintProxyModel final : public QIdentityProxyModel {
public:
    ComboPaintProxyModel(QComboBox *combo, QObject *parent)
        : QIdentityProxyModel(parent), combo_(combo) {}

    bool setData(const QModelIndex &, const QVariant &, int) override { return false; }
    bool setItemData(const QModelIndex &, const QMap<int, QVariant> &) override { return false; }

    QVariant data(const QModelIndex &index,
                  int role = Qt::DisplayRole) const override {
        const QVariant sourceValue = QIdentityProxyModel::data(index, role);
        if (role != Qt::DisplayRole || !g_enabled || !combo_)
            return sourceValue;
        const QString source = sourceValue.toString();
        const QString result = translated(source);
        return result.isEmpty() ? sourceValue : QVariant(result);
    }

private:
    QPointer<QComboBox> combo_;
};

// The wrapper delegates painting to Qt's original combo delegate, supplying
// an identity-proxy index whose DisplayRole alone is translated. All other
// roles, the source model, and selection behavior remain unchanged.
class ComboPaintDelegate final : public QAbstractItemDelegate {
public:
    ComboPaintDelegate(QAbstractItemView *view, QComboBox *combo,
                       QAbstractItemDelegate *original)
        : QAbstractItemDelegate(view), original_(original),
          proxy_(combo, this), fallback_(this) {
        connect(original, &QAbstractItemDelegate::commitData,
                this, &QAbstractItemDelegate::commitData);
        connect(original, &QAbstractItemDelegate::closeEditor,
                this, &QAbstractItemDelegate::closeEditor);
        connect(original, &QAbstractItemDelegate::sizeHintChanged,
                this, &QAbstractItemDelegate::sizeHintChanged);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        if (!index.isValid())
            return;
        UiPaintBoundary::WidgetPaintScope scope(painter, option.widget);
        if (!UiPaintBoundary::isDisplayPainter(painter)) {
            activeDelegate()->paint(painter, option, index);
            return;
        }
        ensureSourceModel(index.model());
        const QModelIndex displayIndex = proxy_.mapFromSource(index);
        activeDelegate()->paint(painter, option, displayIndex);
    }

    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override {
        if (!index.isValid())
            return {};
        ensureSourceModel(index.model());
        return activeDelegate()->sizeHint(option, proxy_.mapFromSource(index));
    }

    // Only painting and measurement see the display proxy. All interactions
    // retain the host's real index/model and the original delegate's behavior.
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option,
                          const QModelIndex &index) const override {
        return activeDelegate()->createEditor(parent, option, index);
    }
    void destroyEditor(QWidget *editor, const QModelIndex &index) const override {
        activeDelegate()->destroyEditor(editor, index);
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override {
        activeDelegate()->setEditorData(editor, index);
    }
    void setModelData(QWidget *editor, QAbstractItemModel *model,
                      const QModelIndex &index) const override {
        activeDelegate()->setModelData(editor, model, index);
    }
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                              const QModelIndex &index) const override {
        activeDelegate()->updateEditorGeometry(editor, option, index);
    }
    bool editorEvent(QEvent *event, QAbstractItemModel *model,
                     const QStyleOptionViewItem &option,
                     const QModelIndex &index) override {
        return activeDelegate()->editorEvent(event, model, option, index);
    }
    bool helpEvent(QHelpEvent *event, QAbstractItemView *view,
                   const QStyleOptionViewItem &option,
                   const QModelIndex &index) override {
        return activeDelegate()->helpEvent(event, view, option, index);
    }

private:
    QAbstractItemDelegate *activeDelegate() const {
        return original_ ? original_.data() : &fallback_;
    }

    void ensureSourceModel(const QAbstractItemModel *model) const {
        if (proxy_.sourceModel() != model)
            proxy_.setSourceModel(const_cast<QAbstractItemModel *>(model));
    }

    QPointer<QAbstractItemDelegate> original_;
    mutable ComboPaintProxyModel proxy_;
    mutable QStyledItemDelegate fallback_;
};

static void installComboDelegate(QComboBox* combo) {
    auto* view = combo ? combo->view() : nullptr;
    if (!view || dynamic_cast<ComboPaintDelegate*>(view->itemDelegate())) return;
    auto* original = view->itemDelegate();
    if (!original) return;
    // Known Qt delegates can consume an identity proxy without private-model casts.
    const char* type = typeid(*original).name();
    if (typeid(*original) != typeid(QItemDelegate) &&
        typeid(*original) != typeid(QStyledItemDelegate) &&
        std::strcmp(type, "class QComboBoxDelegate") != 0 &&
        std::strcmp(type, "class QComboMenuDelegate") != 0) return;
    view->setItemDelegate(new ComboPaintDelegate(view, combo, original));
    view->viewport()->update();
}

// Only wrap the view's *genuinely default* delegate. A custom delegate (which
// CharacterCreator uses for its node / property editors) owns its own paint/editor
// logic; replacing it would silently drop that behavior. Text from custom
// delegates is still translated at render time by the QStyle + QPainter hooks,
// so we only need displayText translation for the stock QStyledItemDelegate.
static bool isDefaultItemDelegate(QAbstractItemView* view) {
    QAbstractItemDelegate* d = view->itemDelegate();
    // A subclass without Q_OBJECT inherits the base metaobject name. RTTI
    // distinguishes it without discarding its paint/editor behavior.
    return d && typeid(*d) == typeid(QStyledItemDelegate);
}

// Install only the display-layer delegate. Standard controls are handled by
// drawText hooks; their source properties remain intact while Qt Widgets
// measures translated display text through its local metric imports.
// Called on Show / Polish as controls appear, and when translation is enabled.
static void applyWidget(QWidget* w) {
    if (!w || !g_enabled) return;
    if (auto* view = qobject_cast<QAbstractItemView*>(w)) {
        // Install when the popup view is created or shown. Calling combo->view()
        // on every combobox at startup would eagerly create hidden popups.
        for (QWidget* owner = view->parentWidget(); owner; owner = owner->parentWidget()) {
            if (auto* combo = qobject_cast<QComboBox*>(owner)) {
                installComboDelegate(combo);
                break;
            }
        }
        if (isDefaultItemDelegate(view) &&
            !dynamic_cast<TranslateDelegate*>(view->itemDelegate())) {
            auto* d = new TranslateDelegate(view);
            view->setItemDelegate(d);
        }
    }
}

// ---------------------------------------------------------------------------
// translatable-string test (used by manual text capture)
// ---------------------------------------------------------------------------
static bool isTranslatableString(const QString& s) {
    QString t = s.trimmed();
    if (t.isEmpty() || containsCjk(t)) return false;
    if (t.size() < 2) return false;
    if (t[0] == '<') return false;                 // HTML
    if (t.startsWith(QLatin1String("http://")) ||
        t.startsWith(QLatin1String("https://"))) return false;
    // numeric detection
    bool numeric = true;
    for (QChar c : t) {
        if (!(c.isDigit() || c == '.' || c == ',' || c == '%' || c == '-' ||
              c == '+' || c == 'e' || c == 'E' || c == ' ')) { numeric = false; break; }
    }
    return !numeric;
}

// ---------------------------------------------------------------------------
// Manual untranslated-text sniffer (Shift + `): walk the live UI read-only and
// append every English string not yet in the dictionary to the user's Desktop
// as <Desktop>\CharacterCreator_untranslated_zh.json (sp-translation-v1, empty values). Each
// press only ADDS entries that aren't already there, never overwrites existing
// ones (so manually filled values survive).  Unlike the old ST_TOUR/ST_TRPROBE
// probes it never mutates the UI and only runs on hotkey.
// ---------------------------------------------------------------------------
static void collectMenuActions(QMenu* menu, const std::function<void(const QString&)>& add,
                               QSet<QMenu*>& visited) {
    if (!menu || visited.contains(menu) || visited.size() >= 1024) return;
    visited.insert(menu);
    for (QAction* a : menu->actions()) {
        if (!a->text().isEmpty()) add(a->text());
        if (a->menu()) collectMenuActions(a->menu(), add, visited);
    }
}

// Walk each item's model recursively so collapsed branches are searched too.
// This reads DisplayRole only; it does not expand nodes or mutate the control.
// Depth and cell budgets keep pathological or cyclic custom models bounded.
static void collectModelDeep(QAbstractItemModel* model,
                             const QModelIndex& parent,
                             const std::function<void(const QString&)>& add,
                             int depth, int& budget, int maxDepth = 64) {
    if (!model || depth > maxDepth || budget <= 0) return;

    const int rows = model->rowCount(parent);
    const int columns = model->columnCount(parent);
    if (rows <= 0 || columns <= 0) return;

    for (int row = 0; row < rows && budget > 0; ++row) {
        const QModelIndex childParent = model->index(row, 0, parent);
        for (int column = 0; column < columns && budget > 0; ++column) {
            const QModelIndex child = model->index(row, column, parent);
            const QVariant value = child.data(Qt::DisplayRole);
            if (value.isValid()) add(value.toString());
            --budget;
        }
        collectModelDeep(model, childParent, add, depth + 1, budget, maxDepth);
    }
}

static void captureUntranslated() {
    std::map<std::string, std::string> pending;
    auto add = [&](const QString& s) {
        if (!isTranslatableString(s)) return;
        std::string k = s.trimmed().toUtf8().constData();
        // The display lookup also accepts mnemonic, spacing and case variants.
        // Do not report a string as missing when the UI already translates it.
        if (k.empty() || !translatedUncached(s).isEmpty()) return;
        pending.emplace(k, "");
    };
    const auto widgets = guardedObjects(QApplication::allWidgets());
    // Shared across all controls so deeply nested or very large models cannot
    // stall the GUI thread for an unbounded amount of time.
    int cellBudget = 20000;
    QSet<QMenu*> menusSeen;
    QSet<QAbstractItemModel*> modelsSeen;
    for (const auto& w : widgets) {
        if (!w) continue;
        if (auto* lbl = qobject_cast<QLabel*>(w)) add(labelSource(lbl));
        if (auto* btn = qobject_cast<QAbstractButton*>(w)) add(btn->text());
        // Capture the UI hint, never user-entered names, paths, email or passwords.
        if (auto* le = qobject_cast<QLineEdit*>(w)) add(le->placeholderText());
        if (auto* cb = qobject_cast<QComboBox*>(w)) {
            add(cb->currentText());
            for (int i = 0; i < cb->count(); ++i) add(cb->itemText(i));
        }
        if (auto* tb = qobject_cast<QTabBar*>(w))
            for (int i = 0; i < tb->count(); ++i) add(tb->tabText(i));
        if (!w->toolTip().isEmpty()) add(w->toolTip());
        if (auto* menu = qobject_cast<QMenu*>(w))
            collectMenuActions(menu, add, menusSeen);
        if (auto* mb = qobject_cast<QMenuBar*>(w))
            for (QAction* a : mb->actions()) {
                add(a->text());
                if (a->menu()) collectMenuActions(a->menu(), add, menusSeen);
            }
        if (auto* tb2 = qobject_cast<QToolBar*>(w))
            for (QAction* a : tb2->actions()) add(a->text());
        if (auto* view = qobject_cast<QAbstractItemView*>(w)) {
            if (view->model() && cellBudget > 0 && !modelsSeen.contains(view->model())) {
                modelsSeen.insert(view->model());
                collectModelDeep(view->model(), QModelIndex(), add,
                                 0, cellBudget);
            }
        }
    }


    // Qt Quick panels do not expose their labels as QWidget children. Capture
    // visible display text only, never TextInput/TextEdit user-entered content.
    std::vector<QPointer<QQuickItem>> quickItems;
    QSet<QQuickWindow*> quickWindows;
    for (const auto& widget : widgets) {
        if (auto* quick = qobject_cast<QQuickWidget*>(widget)) {
            quickItems.push_back(quick->rootObject());
            quickWindows.insert(quick->quickWindow());
        }
    }
    for (const auto& window : guardedObjects(QGuiApplication::allWindows())) {
        if (auto* quick = qobject_cast<QQuickWindow*>(window))
            if (!quickWindows.contains(quick)) quickItems.push_back(quick->contentItem());
    }
    while (!quickItems.empty() && cellBudget > 0) {
        QPointer<QQuickItem> item = quickItems.back();
        quickItems.pop_back();
        if (!item || !item->isVisible()) continue;
        --cellBudget;
        if (item->inherits("QQuickText")) add(item->property("text").toString());
        for (QQuickItem* child : item->childItems()) quickItems.push_back(child);
    }

    // Save to the user's Desktop so it is easy to find.
    wchar_t desktop[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop)) ||
        !desktop[0])
        return;
    const std::wstring path =
        std::wstring(desktop) + L"\\CharacterCreator_untranslated_zh.json";

    // Load whatever was captured on a previous press so we only ADD new keys
    // and never clobber existing ones (including any values already filled in).
    std::map<std::string, std::string> merged;
    QString saveError;
    bool fileExists = false;
    {
        QFile f(QString::fromStdWString(path));
        fileExists = f.exists();
        if (fileExists && !f.open(QIODevice::ReadOnly)) {
            saveError = f.errorString();
        } else if (f.isOpen()) {
            QJsonParseError err{};
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
            if (err.error == QJsonParseError::NoError && doc.isObject() &&
                doc.object().value(QLatin1String("translations")).isObject()) {
                const QJsonObject tr = doc.object()
                                           .value(QLatin1String("translations"))
                                           .toObject();
                for (auto it = tr.constBegin(); it != tr.constEnd(); ++it) {
                    if (!it.value().isString()) {
                        saveError = QStringLiteral("已有采集文件包含非文本译文，已保留原文件。");
                        break;
                    }
                    merged[it.key().toStdString()] = it.value().toString().toStdString();
                }
            } else saveError = QStringLiteral("已有采集文件格式无效，已保留原文件，请先备份并修复。");
        }
    }
    int added = 0;
    for (const auto& kv : pending) {
        if (merged.emplace(kv.first, "").second) ++added;
    }
    // Write only when there are new entries; an empty first capture does not
    // claim to have saved a file that does not exist.
    if (added > 0 && saveError.isEmpty()) {
        std::string json = "{\n  \"schema\": \"sp-translation-v1\",\n"
                           "  \"id\": \"charactercreator-untranslated\",\n"
                           "  \"language\": \"zh-CN\",\n"
                           "  \"description\": \"Shift+` 增量采集的未翻译词条（待填写）\",\n"
                           "  \"translations\": {\n";
        bool first = true;
        for (const auto& kv : merged) {
            if (!first) json += ",\n";
            json += "    \"" + jsonEscape(kv.first) + "\": \"" + jsonEscape(kv.second) + "\"";
            first = false;
        }
        json += "\n  }\n}\n";
        QSaveFile output(QString::fromStdWString(path));
        if (!output.open(QIODevice::WriteOnly) ||
            output.write(json.data(), static_cast<qint64>(json.size())) != static_cast<qint64>(json.size()) ||
            !output.commit()) saveError = output.errorString();
    }
    // Defer the pop-up until after this shortcut event is fully processed, so
    // a modal dialog is never shown from inside the event filter.
    const int         addedCount = added;
    const int         totalCount = static_cast<int>(merged.size());
    const std::wstring savedPath = path;
    QTimer::singleShot(0, QApplication::instance(), [addedCount, totalCount, savedPath, saveError, fileExists]() {
        if (!saveError.isEmpty()) {
            QMessageBox::warning(nullptr, QStringLiteral("采集保存失败"), saveError);
            return;
        }
        const QString summary = QStringLiteral("已捕获 ") + QString::number(addedCount) +
            QStringLiteral(" 条（共 ") + QString::number(totalCount) + QStringLiteral(" 条）。");
        QMessageBox::information(nullptr, QStringLiteral("未翻译词条"),
            (addedCount > 0 || fileExists)
                ? summary + QStringLiteral("\n词典位置：\n") + QString::fromStdWString(savedPath)
                : summary + QStringLiteral("\n当前界面没有可采集的新词条，未生成文件。"));
    });
}

class TranslatorFilter : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* object, QEvent* event) override {
        if ((event->type() == QEvent::ChildAdded || event->type() == QEvent::Show) &&
            (qobject_cast<QQuickItem*>(object) || qobject_cast<QQuickWindow*>(object) ||
             qobject_cast<QQuickWidget*>(object))) queueQuickDisplayScan();
        // Lifecycle handling stays active in English mode. Late/recreated
        // panels and menu bars must retain their observer and toggle controls.
        if (event->type() == QEvent::Show) {
            if (qobject_cast<QWidget*>(object)) queueModuleHookRefresh();
            if (qobject_cast<QMenuBar*>(object)) installAuthorLink();
        }
        if (event->type() == QEvent::ActionAdded && qobject_cast<QMenuBar*>(object)) {
            static bool queued = false;
            if (!queued) {
                queued = true;
                QTimer::singleShot(0, QApplication::instance(), [] {
                    queued = false;
                    installAuthorLink();
                });
            }
        }
        // Wrapped plain-text labels can use QTextLayout rather than exported
        // QPainter::drawText. Cover ordinary unframed instruction labels as
        // well as QMessageBox messages, retaining their source properties.
        if (g_enabled && event->type() == QEvent::Paint) {
            auto* label = qobject_cast<QLabel*>(object);
            const bool messageLabel = label && qobject_cast<QMessageBox*>(label->window()) &&
                (label->objectName() == QLatin1String("qt_msgbox_label") ||
                 label->objectName() == QLatin1String("qt_msgbox_informativelabel"));
            if (label && (messageLabel ||
                (label->wordWrap() && label->frameShape() == QFrame::NoFrame)) &&
                !isElidingLabel(label) &&
                label->textFormat() != Qt::RichText &&
                !label->text().contains(QLatin1Char('<'))) {
                const QString text = translated(label->text());
                if (!text.isEmpty()) {
                    QPainter painter(label);
                    QStyleOption option;
                    option.initFrom(label);
                    label->style()->drawPrimitive(QStyle::PE_Widget, &option, &painter, label);
                    const int margin = label->margin();
                    QRect rect = label->contentsRect().adjusted(margin, margin, -margin, -margin);
                    int flags = static_cast<int>(label->alignment());
                    const int indent = label->indent();
                    if (indent > 0) {
                        if (flags & Qt::AlignLeft) rect.adjust(indent, 0, 0, 0);
                        else if (flags & Qt::AlignRight) rect.adjust(0, 0, -indent, 0);
                        if (flags & Qt::AlignTop) rect.adjust(0, indent, 0, 0);
                        else if (flags & Qt::AlignBottom) rect.adjust(0, 0, 0, -indent);
                    }
                    if (label->wordWrap()) flags |= Qt::TextWordWrap;
                    label->style()->drawItemText(&painter, rect, flags,
                        label->palette(), label->isEnabled(), text, label->foregroundRole());
                    return true;
                }
            }
        }
        // Reserve the configured key before Qt dispatches a host QAction
        // shortcut. Applies to every configured key, including F1-F24.
        // KeyPress alone runs too late in that case.
        if (!g_hotkeyDlgOpen && event->type() == QEvent::ShortcutOverride) {
            auto* key = static_cast<QKeyEvent*>(event);
            const bool captureKey = (key->key() == Qt::Key_AsciiTilde ||
                key->key() == Qt::Key_QuoteLeft) && key->modifiers() == Qt::ShiftModifier;
            if (captureKey || (key->key() == g_toggleKey && key->modifiers() == Qt::NoModifier)) {
                key->accept();
                return true;
            }
        }
        if (event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            // While the rebind dialog is open, it owns the keyboard to capture a
            // new hotkey. Never toggle / sniff in that window.
            if (g_hotkeyDlgOpen) return false;
            // Shift + ` (the key that also yields ~) dumps untranslated text.
            // The reported key is Key_AsciiTilde (~) on most layouts, or
            // Key_QuoteLeft (`) where the shift doesn't remap it: accept both.
            const bool isTildeKey = ke->key() == Qt::Key_AsciiTilde ||
                                    ke->key() == Qt::Key_QuoteLeft;
            if (isTildeKey && ke->modifiers() == Qt::ShiftModifier) {
                if (!ke->isAutoRepeat()) captureUntranslated();
                return true;
            }
            if (ke->key() == g_toggleKey && ke->modifiers() == Qt::NoModifier) {
                if (!ke->isAutoRepeat()) toggleTranslation();
                return true;
            }
            return false;
        }
        if (!g_enabled) return false;
        if (event->type() == QEvent::Show || event->type() == QEvent::Polish) {
            if (auto* w = qobject_cast<QWidget*>(object))
                applyWidget(w);
        }
        return false;
    }
};

// ---------------------------------------------------------------------------
// QPainter::drawText IAT hook (custom-painted text) -- mirrors Substance.
// ---------------------------------------------------------------------------
typedef void(__fastcall* DrawPoint)(QPainter*, const QPoint&, const QString&);
typedef void(__fastcall* DrawPointF)(QPainter*, const QPointF&, const QString&);
typedef void(__fastcall* DrawRect)(QPainter*, const QRect&, int, const QString&, QRect*);
typedef void(__fastcall* DrawRectFOption)(QPainter*, const QRectF&, const QString&, const QTextOption&);
typedef void(__fastcall* DrawRectFAlign)(QPainter*, const QRectF&, int, const QString&, QRectF*);
typedef void(__fastcall* DrawXY)(QPainter*, int, int, const QString&);
typedef void(__fastcall* DrawXYWH)(QPainter*, int, int, int, int, int, const QString&, QRect*);
typedef void(__fastcall* DrawPointF2)(QPainter*, const QPointF&, const QString&, int, int);

static DrawPoint     g_drawPoint     = nullptr;
static DrawPointF    g_drawPointF    = nullptr;
static DrawRect      g_drawRect      = nullptr;
static DrawRectFOption g_drawRectFOption = nullptr;
static DrawRectFAlign g_drawRectFAlign = nullptr;
static DrawXY        g_drawXY        = nullptr;
static DrawXYWH      g_drawXYWH      = nullptr;
static DrawPointF2   g_drawPointF2   = nullptr;

static QString translateElidedUncached(const QString& text) {
    QString base = text;
    base.chop(text.endsWith(QChar(0x2026)) ? 1 : 3);
    base = base.trimmed();
    if (base.size() < 2) return {};
    const std::string low = base.toLower().toUtf8().toStdString();
    auto it = std::lower_bound(
        g_sortedKeys.begin(), g_sortedKeys.end(), low,
        [](const auto& entry, const std::string& value) { return entry.first < value; });
    QString result;
    for (; it != g_sortedKeys.end(); ++it) {
        if (it->first.compare(0, low.size(), low) != 0) break;
        const QString candidate = translated(QString::fromUtf8(it->second.c_str()));
        if (candidate.isEmpty()) continue;
        if (!result.isEmpty() && result != candidate) return {};
        result = candidate;
    }
    return result;
}

static bool isPaintTextCandidate(const QString& text) {
    if (text.size() <= 1) return false;
    bool allValue = true;
    for (QChar c : text) {
        const ushort u = c.unicode();
        if ((u >= 0x3400 && u <= 0x9FFF) || (u >= 0xF900 && u <= 0xFAFF))
            return false;
        if (c.isDigit() || c == QLatin1Char('.') || c == QLatin1Char(',') ||
            c == QLatin1Char('%') || c == QLatin1Char('-') ||
            c == QLatin1Char('+') || c == QLatin1Char('e') ||
            c == QLatin1Char('E') || c == QLatin1Char(' ')) continue;
        allValue = false;
    }
    return !allValue;
}

static QString translatePaint(QPainter* painter, const QString& text) {
    if (!onGuiThread()) return {};
    // Widget-owned style caches are UI too; unscoped image/export paint is not.
    if (!UiPaintBoundary::isDisplayPainter(painter)) return {};
    if (!g_enabled || !isPaintTextCandidate(text)) return {};
    // Cheap reject for values that can never be UI text (numbers, tiny tokens),
    // so the expensive QLabel recovery + fuzzy-normalization path is not hit on
    // every draw (the paint hook runs for every drawText in the whole app).
    // Recover the FULL source from the painted control (Substance approach):
    // an elided QLabel draws "Mater…" but keeps "Material" in its tooltip /
    // property, so translating the elided fragment misses. Read the complete
    // source from the widget being painted and translate that instead. This is
    // what the delegate does for item views (full DisplayRole) and what the
    // graph/elided-label paths do via the owning property / tooltip.
    if (QWidget* dev = dynamic_cast<QWidget*>(painter->device())) {
        if (auto* lbl = qobject_cast<QLabel*>(dev)) {
            const QString full = labelSource(lbl);
            if (!full.isEmpty() && full != text) {
                const QString fullTr = translated(full);
                if (!fullTr.isEmpty()) return fullTr;
            }
        }
    }
    const bool elided = text.endsWith(QChar(0x2026)) || text.endsWith(QLatin1String("..."));
    // A clipped label is not a misspelling. Exact ellipsis entries remain
    // valid, but partial fragments require agreement from every prefix match.
    const QString tr = elided ? dictionaryExact(text.trimmed()) : translated(text);
    if (!tr.isEmpty()) return tr;
    // Elided-text recovery: Qt elides by keeping the head and appending "…", so
    // a collapsed label passes "Mater…" to drawText, which never matches the
    // full key "Material". Find the dictionary key that begins with the elided
    // head only if all matches agree, so an ambiguous fragment never picks an
    // unrelated term. Uses the sorted key table for O(log N + matches) instead of a
    // full scan, so it stays cheap on every paint.
    if (elided) {
        // Do not cache the QLabel recovery above: identical fragments can
        // belong to different controls whose complete source text differs.
        auto& cache = translationCache().elided;
        if (const QString* result = cache.object(text)) return *result;
        const QString result = translateElidedUncached(text);
        cacheResult(cache, text, result);
        return result;
    }
    return {};
}

// Host style sheets may bypass drawItemText. Tint only our labels at the
// final painter boundary, restoring the original pen after every draw.
class PluginLabelPen final {
    QPainter* painter_ = nullptr;
    QPen previous_;
public:
    PluginLabelPen(QPainter* painter, const QString& text) {
        if (!onGuiThread() || !painter || (text != QStringLiteral("中/英") &&
            text != QStringLiteral("Bilibili 神说要凑数汉化"))) return;
        painter_ = painter;
        previous_ = painter->pen();
        // Cover the full native selection rectangle. An inset rounded fill left
        // a pale border around the link on Character Creator's dark menu bar.
        auto* bar = qobject_cast<QMenuBar*>(dynamic_cast<QWidget*>(painter->device()));
        if (bar && g_hoverBar == bar && g_hoverLabel == text) {
            for (QAction* action : bar->actions()) {
                if (action->text() != text) continue;
                painter->save();
                painter->setPen(Qt::NoPen);
                painter->setBrush(QColor(0x3D, 0x50, 0x66));
                painter->drawRect(bar->actionGeometry(action));
                painter->restore();
                break;
            }
        }
        QPen blue = previous_;
        blue.setColor(QColor(0x66, 0xAA, 0xFF));
        painter->setPen(blue);
    }
    ~PluginLabelPen() { if (painter_) painter_->setPen(previous_); }
};

static void hookedDrawPoint(QPainter* p, const QPoint& pt, const QString& t) {
    PluginLabelPen color(p, t);
    QString tr = translatePaint(p, t);
    if (drawPaddedButtonText(p, t, tr)) return;
    if (g_drawPoint) g_drawPoint(p, pt, tr.isEmpty() ? t : tr);
}
static void hookedDrawPointF(QPainter* p, const QPointF& pt, const QString& t) {
    PluginLabelPen color(p, t);
    QString tr = translatePaint(p, t);
    if (drawPaddedButtonText(p, t, tr)) return;
    if (g_drawPointF) g_drawPointF(p, pt, tr.isEmpty() ? t : tr);
}
static void hookedDrawRect(QPainter* p, const QRect& r, int f, const QString& t, QRect* br) {
    PluginLabelPen color(p, t);
    QString tr = translatePaint(p, t);
    // translatePaint only admits a confirmed UI target. Its display rectangle
    // must match the painted text so custom widgets can lay out correctly.
    if (!drawPaddedButtonText(p, t, tr, br) && g_drawRect)
        g_drawRect(p, r, f, tr.isEmpty() ? t : tr, br);
}
static void hookedDrawRectFOption(QPainter* p, const QRectF& r, const QString& t, const QTextOption& o) {
    PluginLabelPen color(p, t);
    QString tr = translatePaint(p, t);
    if (drawPaddedButtonText(p, t, tr)) return;
    if (g_drawRectFOption) g_drawRectFOption(p, r, tr.isEmpty() ? t : tr, o);
}
static void hookedDrawRectFAlign(QPainter* p, const QRectF& r, int f, const QString& t, QRectF* br) {
    PluginLabelPen color(p, t);
    QString tr = translatePaint(p, t);
    QRect paddedBounds;
    if (drawPaddedButtonText(p, t, tr, br ? &paddedBounds : nullptr)) {
        if (br) *br = paddedBounds;
        return;
    }
    if (g_drawRectFAlign) g_drawRectFAlign(p, r, f, tr.isEmpty() ? t : tr, br);
}
static void hookedDrawXY(QPainter* p, int x, int y, const QString& t) {
    PluginLabelPen color(p, t);
    QString tr = translatePaint(p, t);
    if (drawPaddedButtonText(p, t, tr)) return;
    if (g_drawXY) g_drawXY(p, x, y, tr.isEmpty() ? t : tr);
}
static void hookedDrawXYWH(QPainter* p, int x, int y, int w, int h, int f, const QString& t, QRect* br) {
    PluginLabelPen color(p, t);
    QString tr = translatePaint(p, t);
    if (!drawPaddedButtonText(p, t, tr, br) && g_drawXYWH)
        g_drawXYWH(p, x, y, w, h, f, tr.isEmpty() ? t : tr, br);
}
static void hookedDrawPointF2(QPainter* p, const QPointF& pt, const QString& t, int f, int d) {
    PluginLabelPen color(p, t);
    QString tr = translatePaint(p, t);
    if (drawPaddedButtonText(p, t, tr)) return;
    if (g_drawPointF2) g_drawPointF2(p, pt, tr.isEmpty() ? t : tr, f, d);
}

// Patch every import slot in `module` that points at `original`.
class LoadedModuleReference final {
public:
    explicit LoadedModuleReference(const void* address) {
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(address), &module_);
    }
    ~LoadedModuleReference() { if (module_) FreeLibrary(module_); }
    LoadedModuleReference(const LoadedModuleReference&) = delete;
    LoadedModuleReference& operator=(const LoadedModuleReference&) = delete;
    HMODULE get() const { return module_; }
private:
    HMODULE module_ = nullptr;
};

// This module patches drawText; widget_display_metrics.h owns UI layout hooks.
// Translation and measurement mechanisms are allowed when their results stay
// in presentation; project values and internal lookup identifiers stay intact.
static void patchModuleImports(HMODULE module,
                               const std::unordered_map<void*, void*>& replacements) {
    auto* base = reinterpret_cast<unsigned char*>(module);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    const DWORD importRva = nt->OptionalHeader
        .DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!importRva) return;
    auto* desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + importRva);
    for (; desc->Name; ++desc) {
        if (!desc->FirstThunk) continue;
        auto* thunk = reinterpret_cast<IMAGE_THUNK_DATA*>(base + desc->FirstThunk);
        for (size_t i = 0; thunk[i].u1.Function; ++i) {
            void** slot = reinterpret_cast<void**>(&thunk[i].u1.Function);
            void* original = *slot;
            void* replacement = nullptr;
            const auto found = replacements.find(original);
            if (found != replacements.end()) replacement = found->second;
            if (!replacement) continue;
            DWORD old = 0;
            if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) continue;
            InterlockedCompareExchangePointer(reinterpret_cast<PVOID volatile*>(slot), replacement, original);
            DWORD ignored = 0;
            VirtualProtect(slot, sizeof(void*), old, &ignored);
        }
    }
}

static void patchLoadedModuleImports() {
    if (!g_hooksInstalled) return;
    struct Symbol { void* original; void* replacement; };
    const Symbol symbols[] = {
        {(void*)g_drawPoint, (void*)&hookedDrawPoint},
        {(void*)g_drawPointF, (void*)&hookedDrawPointF},
        {(void*)g_drawRect, (void*)&hookedDrawRect},
        {(void*)g_drawRectFOption, (void*)&hookedDrawRectFOption},
        {(void*)g_drawRectFAlign, (void*)&hookedDrawRectFAlign},
        {(void*)g_drawXY, (void*)&hookedDrawXY},
        {(void*)g_drawXYWH, (void*)&hookedDrawXYWH},
        {(void*)g_drawPointF2, (void*)&hookedDrawPointF2},
    };
    std::unordered_map<void*, void*> replacements;
    replacements.reserve(sizeof(symbols) / sizeof(symbols[0]));
    for (const auto& symbol : symbols)
        if (symbol.original) replacements.emplace(symbol.original, symbol.replacement);
    if (replacements.empty()) return;

    HANDLE snapshot = CreateToolhelp32Snapshot(
        TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
    if (snapshot == INVALID_HANDLE_VALUE) return;
    MODULEENTRY32W module{};
    module.dwSize = sizeof(module);
    if (Module32FirstW(snapshot, &module)) {
        do {
            if (_wcsnicmp(module.szModule, kHookDllPrefix, wcslen(kHookDllPrefix)) == 0 ||
                _wcsicmp(module.szModule, kCoreModule) == 0) continue;
            LoadedModuleReference reference(module.modBaseAddr);
            if (auto handle = reference.get()) patchModuleImports(handle, replacements);
        } while (Module32NextW(snapshot, &module));
    }
    CloseHandle(snapshot);
}
static void installDrawTextHooks() {
    if (g_hooksInstalled) return;
    HMODULE qtGui = GetModuleHandleW(kGuiModule);
    if (!qtGui) return;
    g_drawPoint = (DrawPoint)GetProcAddress(qtGui,
        "?drawText@QPainter@@QEAAXAEBVQPoint@@AEBVQString@@@Z");
    g_drawPointF = (DrawPointF)GetProcAddress(qtGui,
        "?drawText@QPainter@@QEAAXAEBVQPointF@@AEBVQString@@@Z");
    g_drawRect = (DrawRect)GetProcAddress(qtGui,
        "?drawText@QPainter@@QEAAXAEBVQRect@@HAEBVQString@@PEAV2@@Z");
    g_drawRectFOption = (DrawRectFOption)GetProcAddress(qtGui,
        "?drawText@QPainter@@QEAAXAEBVQRectF@@AEBVQString@@AEBVQTextOption@@@Z");
    g_drawRectFAlign = (DrawRectFAlign)GetProcAddress(qtGui,
        "?drawText@QPainter@@QEAAXAEBVQRectF@@HAEBVQString@@PEAV2@@Z");
    g_drawXY = (DrawXY)GetProcAddress(qtGui,
        "?drawText@QPainter@@QEAAXHHAEBVQString@@@Z");
    g_drawXYWH = (DrawXYWH)GetProcAddress(qtGui,
        "?drawText@QPainter@@QEAAXHHHHHAEBVQString@@PEAVQRect@@@Z");
    g_drawPointF2 = (DrawPointF2)GetProcAddress(qtGui,
        "?drawText@QPainter@@QEAAXAEBVQPointF@@AEBVQString@@HH@Z");
    g_hooksInstalled = true;
    patchLoadedModuleImports();
}

// ---------------------------------------------------------------------------
// GUI-thread worker: waits for QApplication, then installs the engine.
// ---------------------------------------------------------------------------
static const QString kAuthorUrl = QStringLiteral("https://space.bilibili.com/281243426?spm_id_from=333.1007.0.0");


static void repaintAll(const WidgetSnapshot& widgets) {
    for (const auto& w : widgets) {
        if (w && w->isVisible()) w->update();
    }
    // The dock / central content can finish re-laying-out on a deferred
    // LayoutRequest *after* this toggle returns, which would leave the panels
    // showing the previous frame.  Repaint again on the next loop iteration so
    // the custom / docked controls redraw at the settled Chinese/English width.
    QTimer::singleShot(0, QApplication::instance(), [] {
        for (const auto& w : guardedObjects(QApplication::allWidgets()))
            if (w && w->isVisible()) w->update();
    });
}

static void refreshLayouts(const WidgetSnapshot& widgets) {
    for (const auto& w : widgets) {
        // QMenuBar's internal layout uses cached action geometries and does not
        // tolerate a blanket invalidate during startup; invalidating it can make
        // actionGeometry() return garbage and blank the top menu bar. Leave menu
        // bars/menus alone here; toggleTranslation() nudges the menu bar with a
        // StyleChange (which triggers its itemsDirty -> calcActionRects) when the
        // user actually switches language.
        if (qobject_cast<QMenuBar*>(w) || qobject_cast<QMenu*>(w))
            continue;
        if (w && WidgetDisplayMetrics::patchedSlots) {
            QEvent fontChange(QEvent::FontChange);
            QCoreApplication::sendEvent(w, &fontChange);
        }
        if (qobject_cast<QTabBar*>(w)) {
            QEvent styleChange(QEvent::StyleChange);
            QCoreApplication::sendEvent(w, &styleChange);
        }
        if (w) w->updateGeometry();
        if (w && w->layout()) w->layout()->invalidate();
    }
}


static QPointer<QAction> g_langAction;
static QPointer<QAction> g_authorAction;
static QPointer<QMenuBar> g_authorLinkBar;   // kept for the hotkey-dialog parent

static void openHotkeyDialog() {
    static QPointer<ToggleHotkeyDialog> g_hotkeyDlg;
    if (g_hotkeyDlg) {
        // A hidden dialog may still have a deferred delete pending. Do not
        // create a second one whose shared state the old destructor can clear.
        if (g_hotkeyDlg->isVisible()) {
            g_hotkeyDlg->raise();
            g_hotkeyDlg->activateWindow();
        }
        return;
    }
    QWidget* parent = g_authorLinkBar ? g_authorLinkBar->window() : nullptr;
    auto* dlg = new ToggleHotkeyDialog(parent, g_toggleKey, g_hotkeyDlgOpen,
        ChineseHotkeyConfig::path(QStringLiteral("CharacterCreatorChinese")));
    // Keep the shared dialog's compact layout and scoped styling.
    g_hotkeyDlg = dlg;
    g_hotkeyDlgOpen = true;
    QObject::connect(dlg, &QObject::destroyed, [] {
        g_hotkeyDlg = nullptr;
        g_hotkeyDlgOpen = false;
    });
    dlg->show(); dlg->raise();
}

class LangMouseFilter : public QObject {
public:
    LangMouseFilter(QObject* p) : QObject(p) {}
    bool eventFilter(QObject* obj, QEvent* ev) override {
        auto* mb = qobject_cast<QMenuBar*>(obj);
        if (!mb) return false;
        if (ev->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(ev);
            const bool overLink =
                (g_langAction &&
                 mb->actionGeometry(g_langAction).contains(me->pos())) ||
                (g_authorAction &&
                 mb->actionGeometry(g_authorAction).contains(me->pos()));
            if (overLink) mb->setCursor(Qt::PointingHandCursor);
            else mb->unsetCursor();
            QAction* hovered = mb->actionAt(me->pos());
            const QString label = overLink && hovered ? hovered->text() : QString();
            if (g_hoverBar != mb || g_hoverLabel != label) {
                g_hoverBar = mb;
                g_hoverLabel = label;
                mb->update();
            }
            return false;
        }
        if (ev->type() == QEvent::Leave) {
            pressed_ = false;
            mb->unsetCursor();
            if (g_hoverBar == mb) {
                g_hoverBar = nullptr;
                g_hoverLabel.clear();
            }
            mb->update();
            return false;
        }
        // Qt reports the second press of a double-click as MouseButtonDblClick,
        // not MouseButtonPress. Handle both so a double-click's second release
        // still reaches the toggle below instead of falling through to the
        // menu bar (which caused the "not following the hand" lag).
        if (obj && (ev->type() == QEvent::MouseButtonPress ||
                    ev->type() == QEvent::MouseButtonDblClick) && g_langAction) {
            if (!ev->spontaneous()) return false;           // ignore synthetic events
            auto* me = static_cast<QMouseEvent*>(ev);
            if (mb && mb->actionGeometry(g_langAction).contains(me->pos())) {
                if (me->button() == Qt::RightButton) {
                    openHotkeyDialog();
                    return true;                       // consume right-click on 中/英
                }
                if (me->button() == Qt::LeftButton) {
                    pressed_ = true;
                    return true;                       // consume left-click on 中/英
                }
            }
        } else if (obj && ev->type() == QEvent::MouseButtonRelease && g_langAction && pressed_) {
            if (!ev->spontaneous()) return false;           // ignore synthetic events
            auto* me = static_cast<QMouseEvent*>(ev);
            if (me->button() == Qt::LeftButton) {
                pressed_ = false;
                if (mb && mb->actionGeometry(g_langAction).contains(me->pos()))
                    g_langAction->trigger();            // use the same path as keyboard activation
                return true;
            }
        }
        return false;
    }
private:
    bool pressed_ = false;
};

static void installAuthorLink() {
    if (g_authorLinkBar) return;      // already installed on this bar
    QMenuBar* mb = nullptr;
    QAction* helpAction = nullptr;
    for (const auto& w : guardedObjects(QApplication::allWidgets())) {
        auto* menu = qobject_cast<QMenuBar*>(w);
        auto* host = menu ? qobject_cast<QMainWindow*>(menu->parentWidget()) : nullptr;
        if (!host) continue;
        for (QAction* action : menu->actions()) {
            QString label = action->text();
            label.remove(QLatin1Char('&'));
            const bool isHelpMenu = action->menu() &&
                action->menu()->objectName() == QLatin1String("qtHelpMenu");
            if (isHelpMenu || label == QStringLiteral("帮助") ||
                label.compare(QLatin1String("Help"), Qt::CaseInsensitive) == 0) {
                const bool isMain = menu->objectName() == QLatin1String("menubar") &&
                    host->objectName() == QLatin1String("MainWindow");
                if (!mb || isMain) {
                    mb = menu;
                    helpAction = action;
                }
                break;
            }
        }
        // The installed mainwindow.ui names these objects explicitly. Prefer
        // that menu when another QMainWindow also has its own Help action.
        if (mb && menu->objectName() == QLatin1String("menubar") &&
            host->objectName() == QLatin1String("MainWindow")) break;
    }
    if (!mb || !helpAction) return;

    // "中/英" as a real menu-bar action -> inherits the exact Help item style.
    QAction* langAct = new QAction(QStringLiteral("中/英"), mb);
    langAct->setObjectName(QStringLiteral("charactercreator_lang"));
    g_langAction = langAct;
    QObject::connect(langAct, &QAction::triggered, mb, [] { toggleTranslation(); });
    mb->installEventFilter(new LangMouseFilter(mb));   // right-click -> hotkey dialog
    mb->setMouseTracking(true);
    const auto acts = mb->actions();
    int idx = helpAction ? acts.indexOf(helpAction) : -1;
    QAction* after = (idx >= 0 && idx + 1 < acts.size()) ? acts[idx + 1] : nullptr;
    if (after) mb->insertAction(after, langAct); else mb->addAction(langAct);

    // Author link as a real menu-bar action (same style as 中/英), each
    // opening its link on click.  Their labels are tinted blue in
    // ChineseProxyStyle::drawItemText.
    QAction* afterLang = nullptr;
    {
        const auto as = mb->actions();
        int li = as.indexOf(langAct);
        afterLang = (li >= 0 && li + 1 < as.size()) ? as[li + 1] : nullptr;
    }
    auto addLink = [&](const QString& label, const QString& url,
                       const char* obj) -> QAction* {
        auto* act = new QAction(label, mb);
        act->setObjectName(QLatin1String(obj));
        act->setData(url);
        QObject::connect(act, &QAction::triggered, [act] {
            const QString u = act->data().toString();
            if (!u.isEmpty()) QDesktopServices::openUrl(QUrl(u));
        });
        if (afterLang) mb->insertAction(afterLang, act);
        else mb->addAction(act);
        return act;
    };
    g_authorAction = addLink(QStringLiteral("Bilibili 神说要凑数汉化"),
                             kAuthorUrl, "charactercreator_author");


    g_authorLinkBar = mb;
}

static void RunOnGuiThread(QApplication* app) {
    g_guiThreadId.store(GetCurrentThreadId(), std::memory_order_relaxed);
    QObject::connect(app, &QCoreApplication::aboutToQuit, app, [] {
        g_guiThreadId.store(0, std::memory_order_relaxed);
    });
    g_plugInDir = QString::fromStdWString(SelfDirW());
    QString hotkeyError;
    g_toggleKey = ChineseHotkeyConfig::load(
        ChineseHotkeyConfig::path(QStringLiteral("CharacterCreatorChinese")), &hotkeyError);
    if (!hotkeyError.isEmpty()) OutputDebugStringW(
        reinterpret_cast<LPCWSTR>(hotkeyError.utf16()));
    // Phase 1: QApplication exists and execution is on its GUI thread.
    // Install every hook that can be resolved immediately.
    loadDictionaries();
    WidgetDisplayMetrics::install(+[](const QString& text) {
        return hasLayoutPadding(text) ? QString() : translated(text);
    });
    if (!g_quickDisplays)
        g_quickDisplays = new CharacterCreatorQuickDisplay::Manager(translatedQuickText, app);
    installProxyStyle();
    const auto widgets = guardedObjects(QApplication::allWidgets());
    applyTranslations(widgets);
    installDrawTextHooks();
    refreshLayouts(widgets);
    app->installEventFilter(new TranslatorFilter(app));
    scanQuickDisplays();
    installAuthorLink();
}

static DWORD WINAPI Worker(LPVOID) {
    constexpr unsigned requiredQtMajor = 5;
    if (!CharacterCreatorQtCompatibility::supportedRuntime(qVersion(),
                                                     requiredQtMajor)) {
        return 2;
    }
    // Imported function slots and queued UI callbacks outlive the injecting
    // caller. Keep their code mapped for the rest of this process.
    HMODULE pinned = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_PIN,
                           reinterpret_cast<LPCWSTR>(g_selfModule), &pinned))
        return 3;
    QApplication* app = nullptr;
    // Wait up to ~300s for QApplication. CharacterCreator can block on licensing /
    // update checks before the GUI is created, so allow a generous window and
    // report a clear diagnostic if we ever give up.
    for (int i = 0;
         i < CharacterCreatorHookLifecycle::kApplicationWaitAttempts; ++i) {
        if (QCoreApplication::instance()) {
            app = qobject_cast<QApplication*>(QCoreApplication::instance());
            if (app) break;
        }
        Sleep(CharacterCreatorHookLifecycle::kApplicationWaitIntervalMs);
    }
    if (!app) {
        return 1;
    }
    QMetaObject::invokeMethod(app, [app](){
        try { RunOnGuiThread(app); }
        catch (...) { OutputDebugStringW(L"CharacterCreatorChinese initialization failed"); }
    }, Qt::QueuedConnection);
    return 0;
}

// ---------------------------------------------------------------------------
BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);
        g_selfModule = hinst;

        HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
        if (h) CloseHandle(h);
    }
    return TRUE;
}
