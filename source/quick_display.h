#pragma once

#include <functional>
#include <QtCore/QHash>
#include <QtCore/QMetaProperty>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlEngine>
#include <QtQuick/QQuickItem>

// A native Qt Quick Text renders a private copy of the translation. The host
// Text retains its text, bindings, selection operands and export/rename values.
// Only its ItemHasContents rendering flag is suppressed while the copy is active.
// No QTranslator, private Qt ABI, global metrics hook or polling is required.
namespace CharacterCreatorQuickDisplay {

inline bool isOverlay(const QObject* object) {
    return object && object->objectName() == QLatin1String("__cc_render_overlay");
}

class TextDisplay final : public QObject {
public:
    using Lookup = std::function<QString(QQuickItem*, const QString&)>;

    TextDisplay(QQuickItem* source, QQmlComponent* component, Lookup lookup)
        : QObject(source), source_(source), component_(component), lookup_(std::move(lookup)) {
        timer_.setSingleShot(true);
        timer_.setInterval(0);
        QObject::connect(&timer_, &QTimer::timeout, this, [this] { refresh(); });
        const int property = source->metaObject()->indexOfProperty("text");
        if (property >= 0) {
            const auto notify = source->metaObject()->property(property).notifySignal();
            const int start = timer_.metaObject()->indexOfSlot("start()");
            QObject::connect(source, notify, &timer_, timer_.metaObject()->method(start));
        }
        refresh();
    }

    ~TextDisplay() override {
        // Usually source_ is already null during host destruction. Restoration
        // also makes an explicit manager teardown safe for a still-live scene.
        restore();
    }

    void refresh() {
        if (!source_) return;
        const QString source = source_->property("text").toString();
        const QString target = lookup_(source_, source);
        if (target.isEmpty() || target == source) {
            if (display_) display_->setVisible(false);
            restore();
            return;
        }
        if (!display_ && !createDisplay()) return;
        display_->setProperty("text", target);
        if (!active_) {
            hadContents_ = source_->flags().testFlag(QQuickItem::ItemHasContents);
            active_ = true;
        }
        // Mark existing paint content dirty before clearing the flag. Qt 5's
        // update() is a no-op after ItemHasContents has been cleared; reversing
        // this order leaves the old English scene node visible underneath.
        source_->update();
        source_->setFlag(QQuickItem::ItemHasContents, false);
        display_->setVisible(true);
        display_->update();
    }

    QQuickItem* display() const { return display_; }

private:
    bool createDisplay() {
        if (!component_ || !source_) return false;
        // Most numeric values and user asset names never need a display copy.
        // Allocate native QML text and its appearance bindings only on a hit.
        auto* display = qobject_cast<QQuickItem*>(component_->beginCreate(
            component_->engine()->rootContext()));
        if (!display) return false;
        display_ = display;
        display->QObject::setParent(this);
        display->setProperty("sourceItem", QVariant::fromValue(source_.data()));
        display->setParentItem(source_);
        component_->completeCreate();
        display->setVisible(false);
        return true;
    }

    void restore() {
        if (source_ && active_) {
            source_->setFlag(QQuickItem::ItemHasContents, hadContents_);
            source_->update();
        }
        active_ = false;
    }
    QPointer<QQuickItem> source_;
    QPointer<QQuickItem> display_;
    QPointer<QQmlComponent> component_;
    Lookup lookup_;
    QTimer timer_;
    bool active_ = false;
    bool hadContents_ = false;
};

class Manager final : public QObject {
public:
    explicit Manager(TextDisplay::Lookup lookup, QObject* parent = nullptr)
        : QObject(parent), lookup_(std::move(lookup)) {}

    ~Manager() override {
        const auto displays = displays_.values();
        displays_.clear();
        for (auto* display : displays) delete display;
    }

    void observe(QQuickItem* root) {
        if (!root || isOverlay(root)) return;
        // Snapshot before attaching children; recursively visiting our own
        // display copies would otherwise cause unbounded nesting.
        const auto children = root->childItems();
        if (root->inherits("QQuickText") && !displays_.contains(root)) {
            QQmlEngine* engine = qmlEngine(root);
            if (engine) {
                QQmlComponent* component = components_.value(engine);
                if (!component) {
                    component = new QQmlComponent(engine, this);
                    component->setData(qml(), QUrl(QStringLiteral("cc-display-copy.qml")));
                    if (!component->isReady()) {
                        qWarning("CharacterCreator display component: %s",
                                 qPrintable(component->errorString()));
                        delete component;
                        return;
                    }
                    components_.insert(engine, component);
                    QObject::connect(engine, &QObject::destroyed, this, [this, engine] {
                        delete components_.take(engine);
                    });
                }
                auto* display = new TextDisplay(root, component, lookup_);
                displays_.insert(root, display);
                QObject::connect(root, &QObject::destroyed, this, [this, root] {
                    displays_.remove(root);
                });
            }
        }
        for (auto* child : children) observe(child);
    }

    void refresh() {
        const auto displays = displays_.values();
        for (auto* display : displays) display->refresh();
    }

    QQuickItem* displayFor(QQuickItem* source) const {
        const auto* controller = displays_.value(source);
        return controller ? controller->display() : nullptr;
    }

    int count() const { return displays_.size(); }

private:
    static QByteArray qml() {
        // Qt renders both plain and rich text, font fitting, wrapping and
        // elision. Bindings follow host appearance without replacing it.
        // Link signals retain their URLs and are forwarded to the host handler.
        return R"QML(import QtQuick 2.12
Text {
    objectName: "__cc_render_overlay"
    property Item sourceItem
    width: !sourceItem.clip && Math.abs(sourceItem.width - sourceItem.implicitWidth) < 0.5
           ? implicitWidth : sourceItem.width
    height: !sourceItem.clip && Math.abs(sourceItem.height - sourceItem.implicitHeight) < 0.5
            ? implicitHeight : sourceItem.height
    font: sourceItem.font
    color: sourceItem.color
    linkColor: sourceItem.linkColor
    antialiasing: sourceItem.antialiasing
    style: sourceItem.style
    styleColor: sourceItem.styleColor
    LayoutMirroring.enabled: false
    horizontalAlignment: sourceItem.effectiveHorizontalAlignment
    verticalAlignment: sourceItem.verticalAlignment
    wrapMode: sourceItem.wrapMode
    textFormat: sourceItem.textFormat
    elide: sourceItem.elide
    maximumLineCount: sourceItem.maximumLineCount
    lineHeight: sourceItem.lineHeight
    lineHeightMode: sourceItem.lineHeightMode
    fontSizeMode: sourceItem.fontSizeMode
    minimumPixelSize: sourceItem.minimumPixelSize
    minimumPointSize: sourceItem.minimumPointSize
    renderType: sourceItem.renderType
    baseUrl: sourceItem.baseUrl
    topPadding: sourceItem.topPadding
    bottomPadding: sourceItem.bottomPadding
    leftPadding: sourceItem.leftPadding
    rightPadding: sourceItem.rightPadding
    onLinkActivated: sourceItem.linkActivated(link)
    onLinkHovered: sourceItem.linkHovered(link)
})QML";
    }
    TextDisplay::Lookup lookup_;
    QHash<QQuickItem*, TextDisplay*> displays_;
    QHash<QQmlEngine*, QQmlComponent*> components_;
};

} // namespace CharacterCreatorQuickDisplay
