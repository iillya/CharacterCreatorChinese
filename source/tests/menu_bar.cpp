#include "../hook.cpp"
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QCommonStyle>
#include <QtWidgets/QListView>
#include <QtGui/QImage>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>
#include <iostream>
#include <thread>

class DeletePeerOnStyleChange final : public QObject {
public:
    QPointer<QWidget> peer;
    bool eventFilter(QObject*, QEvent* event) override {
        if (event->type() == QEvent::StyleChange && peer) delete peer.data();
        return false;
    }
};

// Deliberately has no Q_OBJECT: Qt reports the base metaobject class name.
class HostEditorDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&,
                          const QModelIndex&) const override {
        auto* editor = new QLineEdit(parent);
        editor->setObjectName(QStringLiteral("hostEditor"));
        return editor;
    }
};

class CaptureControlStyle final : public QCommonStyle {
public:
    mutable QString text;
    mutable QStyle::State state;
    void drawControl(ControlElement, const QStyleOption* option, QPainter*,
                     const QWidget*) const override {
        if (const auto* item = qstyleoption_cast<const QStyleOptionMenuItem*>(option)) {
            text = item->text;
            state = item->state;
        } else if (const auto* view = qstyleoption_cast<const QStyleOptionViewItem*>(option))
            text = view->text;
    }
};

class ListComboStyle final : public QProxyStyle {
public:
    ListComboStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {}
    int styleHint(StyleHint hint, const QStyleOption* option = nullptr, const QWidget* widget = nullptr, QStyleHintReturn* result = nullptr) const override {
        if (hint == SH_ComboBox_Popup) return 0;
        return QProxyStyle::styleHint(hint, option, widget, result);
    }
};

class AlignedButton final : public QPushButton {
public:
    QString source, translatedLabel;
    QRect textRect;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), Qt::white);
        p.setPen(Qt::black);
        textRect = paddedButtonTextRect(&p, source);
        drawPaddedButtonText(&p, source, translatedLabel);
    }
};

int main(int argc, char** argv) {
    std::cout.setf(std::ios::unitbuf);
    QApplication app(argc, argv);
    g_guiThreadId.store(GetCurrentThreadId());
    app.installEventFilter(new TranslatorFilter(&app));

    QMainWindow other;
    for (int i = 0; i < 4; ++i)
        other.menuBar()->addMenu(QStringLiteral("Other %1").arg(i));
    other.menuBar()->addMenu(QStringLiteral("Help"));

    QMainWindow main;
    main.setObjectName(QStringLiteral("MainWindow"));
    QMenuBar* bar = main.menuBar();
    bar->setObjectName(QStringLiteral("menubar"));
    bar->addMenu(QStringLiteral("File"));
    bar->addMenu(QStringLiteral("Edit"));
    bar->addMenu(QStringLiteral("Render"));
    auto* help = bar->addMenu(QStringLiteral("&Help"));
    help->setObjectName(QStringLiteral("qtHelpMenu"));
    app.processEvents();
    app.processEvents();

    const auto actions = bar->actions();
    const int helpIndex = actions.indexOf(help->menuAction());
    const bool ok = g_authorLinkBar == bar && g_langAction && g_authorAction &&
        helpIndex >= 0 && actions.value(helpIndex + 1) == g_langAction &&
        actions.value(helpIndex + 2) == g_authorAction &&
        g_langAction->text() == QStringLiteral("中/英") &&
        g_authorAction->data().toString() == kAuthorUrl;
    std::cout << (ok ? "menu actions PASS\n" : "menu actions FAIL\n");

    const bool originalEnabled = g_enabled;
    if (g_langAction) g_langAction->trigger();
    const bool actionToggled = g_langAction && g_enabled != originalEnabled;
    if (g_langAction) g_langAction->trigger();
    const bool actionActivation = actionToggled && g_enabled == originalEnabled;
    std::cout << (actionActivation ? "language QAction activation PASS\n" : "language QAction activation FAIL\n");

    g_translations["File"] = QStringLiteral("文件").toUtf8().toStdString();
    const QFontMetrics metrics(bar->font());
    const int sourceWidth = metrics.horizontalAdvance(QStringLiteral("File"));
    g_enabled = false;
    const bool sourceMetrics = metrics.horizontalAdvance(QStringLiteral("File")) == sourceWidth;
    g_enabled = true;
    std::cout << (sourceMetrics ? "source font metrics PASS\n" : "source font metrics FAIL\n");
    const QString padded = QStringLiteral("Load Default Project") + QString(52, QLatin1Char(' '));
    QImage image(1, 1, QImage::Format_ARGB32);
    QPainter painter(&image);
    const bool paddedWidth = hasLayoutPadding(padded) &&
        paddedButtonTextRect(&painter, padded).isNull();
    int key = Qt::Key_F12;
    bool dialogOpen = false;
    ToggleHotkeyDialog dialog(&main, key, dialogOpen, QStringLiteral("unused-test.json"));
    auto* title = dialog.findChild<QLabel*>(QStringLiteral("hotkeyTitle"));
    auto* instruction = dialog.findChild<QLabel*>(QStringLiteral("hotkeyInstruction"));
    const bool hotkeyLayout = title && instruction &&
        title->font().pointSizeF() == instruction->font().pointSizeF() &&
        dialog.sizeHint().width() >= instruction->minimumWidth();
    std::cout << (hotkeyLayout ? "hotkey dialog layout PASS\n" : "hotkey dialog layout FAIL\n");
    g_translations["General"] = QStringLiteral("常规").toUtf8().toStdString();
    main.show();
    auto* capture = new CaptureControlStyle;
    ChineseProxyStyle comboStyle(capture);
    QStyleOptionMenuItem menuItem;
    menuItem.text = QStringLiteral("General");
    comboStyle.drawControl(QStyle::CE_MenuItem, &menuItem, &painter, bar);
    const bool menuTranslated = capture->text == QStringLiteral("常规") &&
        menuItem.text == QStringLiteral("General");
    QStyleOptionViewItem viewItem;
    viewItem.text = QStringLiteral("General");
    comboStyle.drawControl(QStyle::CE_ItemViewItem, &viewItem, &painter, bar);
    const bool viewTranslated = capture->text == QStringLiteral("常规") &&
        viewItem.text == QStringLiteral("General");
    const bool comboPopup = menuTranslated && viewTranslated;
    std::cout << (comboPopup ? "combo popup display PASS\n" : "combo popup display FAIL\n");
    QStyleOptionMenuItem barItem;
    barItem.text = QStringLiteral("Bilibili 神说要凑数汉化");
    barItem.state = QStyle::State_Enabled | QStyle::State_Selected |
                    QStyle::State_MouseOver;
    comboStyle.drawControl(QStyle::CE_MenuBarItem, &barItem, &painter, bar);
    const bool customHover = !(capture->state & QStyle::State_Selected) &&
                             !(capture->state & QStyle::State_MouseOver);
    barItem.text = QStringLiteral("Help");
    comboStyle.drawControl(QStyle::CE_MenuBarItem, &barItem, &painter, bar);
    const bool regularHover = capture->state & QStyle::State_Selected;
    const bool menuHover = customHover && regularHover;
    std::cout << (menuHover ? "menu hover style PASS\n" : "menu hover style FAIL\n");
    QComboBox untouched;
    const bool initiallyLazy = !untouched.findChild<QAbstractItemView*>();
    applyWidget(&untouched);
    const bool lazyCombo = initiallyLazy && !untouched.findChild<QAbstractItemView*>();
    std::cout << (lazyCombo ? "combo lazy initialization PASS\n" :
                              "combo lazy initialization FAIL\n");
    QComboBox combo;
    auto* nativeStyle = new ListComboStyle;
    nativeStyle->setParent(&combo);
    combo.setStyle(nativeStyle);
    combo.addItem(QStringLiteral("General"), 42);
    combo.addItem(QStringLiteral("File"), 43);
    combo.setFont(QFont(QStringLiteral("Microsoft YaHei"), 12));
    combo.resize(280, 45);
    combo.show();
    combo.showPopup();
    app.processEvents();
    auto* originalModel = combo.model();
    const bool installedOnPopup = dynamic_cast<ComboPaintDelegate*>(
        combo.view()->itemDelegate()) != nullptr;
    auto render = [&](bool owned = true) {
        QImage result(280, 45, QImage::Format_ARGB32);
        result.fill(Qt::white);
        QPainter target(&result);
        QStyleOptionViewItem option;
        option.initFrom(combo.view());
        option.widget = owned ? combo.view() : nullptr;
        option.rect = QRect(0, 0, 280, 45);
        option.state |= QStyle::State_Enabled;
        option.decorationSize = QSize(16, 16);
        combo.view()->itemDelegate()->paint(&target, option, combo.model()->index(0, 0));
        return result;
    };
    g_enabled = false;
    const QImage english = render();
    g_enabled = true;
    const QImage chineseImage = render();
    const bool exportRetainsSource = render(false) == english;
    combo.setCurrentIndex(1);
    const bool nativeCombo = installedOnPopup && exportRetainsSource &&
        english != chineseImage && combo.model() == originalModel &&
        combo.itemText(0) == QStringLiteral("General") &&
        combo.currentText() == QStringLiteral("File") && combo.currentData().toInt() == 43;
    std::cout << (nativeCombo ? "native combo paint and values PASS\n" : "native combo paint and values FAIL\n");
    bool alignment = true;
    for (int width : {600, 870}) {
        int firstAnchor = -1;
        const QStringList names{QStringLiteral("qtCreateCharacterPushButton"),
            QStringLiteral("qtLoadHdNeutralPushButton"), QStringLiteral("qtConvertGameBasePushButton"),
            QStringLiteral("qtConvertToNonStdPushButton"), QStringLiteral("qtAvatarPoseOffsetPushButton"),
            QStringLiteral("qtEditMeshPushButton"), QStringLiteral("qtAdjustBonePushButton"),
            QStringLiteral("qtAdjustSkinnedBoneBasisButton"), QStringLiteral("qtEditSpringPushButton"),
            QStringLiteral("qtAdjustContactPointPushButton"), QStringLiteral("qtCharacterCollisionShapePushButton"),
            QStringLiteral("futurePaddedAction")};
        const QStringList labels{QStringLiteral("创建角色"), QStringLiteral("加载 CC5 HD 中性基底"),
            QStringLiteral("转换为游戏基底"), QStringLiteral("优化与减面"), QStringLiteral("姿势偏移"),
            QStringLiteral("编辑网格"), QStringLiteral("调整骨骼"), QStringLiteral("比例"),
            QStringLiteral("编辑弹簧"), QStringLiteral("调整地面接触"), QStringLiteral("碰撞体"),
            QStringLiteral("同类新按钮")};
        for (int index=0; index<names.size(); ++index) {
            AlignedButton button;
            button.setObjectName(names[index]);
            button.setLayoutDirection(Qt::RightToLeft);
            button.source = QStringLiteral("Create Character") + QString(59, QLatin1Char(' '));
            button.translatedLabel = labels[index];
            button.setFont(QFont(QStringLiteral("Microsoft YaHei"), 12));
            button.resize(width, 60);
            button.show();
            app.processEvents();
            const QImage rendered = button.grab().toImage();
            int firstInk = width;
            for (int y = 0; y < rendered.height(); ++y)
                for (int x = 0; x < rendered.width(); ++x)
                    if (qGray(rendered.pixel(x, y)) < 100) firstInk = qMin(firstInk, x);
            if (firstAnchor < 0) firstAnchor = button.textRect.left();
            alignment = alignment && firstAnchor == button.textRect.left() &&
                firstInk >= firstAnchor && firstInk <= firstAnchor + 4;
        }
        AlignedButton ordinary;
        ordinary.resize(width,60);
        ordinary.setLayoutDirection(Qt::RightToLeft);
        ordinary.source = QStringLiteral("Create Character");
        ordinary.translatedLabel = QStringLiteral("创建角色");
        ordinary.show();
        app.processEvents();
        ordinary.grab();
        alignment = alignment && !ordinary.textRect.isValid();
        ordinary.setLayoutDirection(Qt::LeftToRight);
        ordinary.source += QString(59, QLatin1Char(' '));
        ordinary.grab();
        alignment = alignment && !ordinary.textRect.isValid();
    }
    std::cout << (alignment ? "button rendered alignment PASS\n" : "button rendered alignment FAIL\n");
    bool nativeAlignment = true;
    for (int width : {600,870}) {
        ChineseProxyStyle alignedButtonStyle(QStyleFactory::create(QStringLiteral("Fusion")));
        QPushButton button;
        button.setStyle(&alignedButtonStyle);
        button.setLayoutDirection(Qt::RightToLeft);
        button.setFont(QFont(QStringLiteral("Microsoft YaHei"),12));
        button.resize(width,60);
        QPixmap icon(30,30);
        icon.fill(Qt::red);
        button.setIcon(QIcon(icon));
        button.setIconSize(icon.size());
        button.show();
        const auto iconBounds = [](const QImage& rendered) {
            QRect bounds;
            for (int y=0; y<rendered.height(); ++y)
                for (int x=0; x<rendered.width(); ++x) {
                    const QColor pixel=rendered.pixelColor(x,y);
                    if (pixel.red()>200 && pixel.green()<70 && pixel.blue()<70)
                        bounds=bounds.united(QRect(x,y,1,1));
                }
            return bounds;
        };
        for (const auto& pair : {qMakePair(QStringLiteral("Pose Offset"),QStringLiteral("姿势偏移")),
                                 qMakePair(QStringLiteral("Convert to Game Base"),QStringLiteral("转换为游戏基底")),
                                 qMakePair(QStringLiteral("Adjust Floor Contacts"),QStringLiteral("调整地面接触"))}) {
            g_translations[pair.first.toUtf8().toStdString()]=pair.second.toUtf8().toStdString();
            const QString source=pair.first+QString(60,QLatin1Char(' '));
            button.setText(source);
            g_enabled=false;
            const QImage original=button.grab().toImage();
            g_enabled=true;
            const QImage localized=button.grab().toImage();
            const int anchor=button.contentsRect().left()+button.contentsRect().width()*2/5;
            int firstInk=width;
            for (int y=5; y<localized.height()-5; ++y)
                for (int x=anchor; x<localized.width()-5; ++x)
                    if (qGray(localized.pixel(x,y))<100 && localized.pixelColor(x,y).red()<150)
                        firstInk=qMin(firstInk,x);
            nativeAlignment=nativeAlignment && button.text()==source &&
                !iconBounds(original).isEmpty() && iconBounds(original)==iconBounds(localized) &&
                firstInk>=anchor && firstInk<=anchor+4;
        }
    }
    std::cout << (nativeAlignment ? "native button icon and text alignment PASS\n" : "native button icon and text alignment FAIL\n");
    g_translations["Template"] = QStringLiteral("预设").toUtf8().toStdString();
    g_translations["Custom"] = QStringLiteral("自定义").toUtf8().toStdString();
    QQmlEngine quickEngine;
    QQmlComponent quickComponent(&quickEngine);
    quickComponent.setData("import QtQuick 2.12\nItem { property string source: "
        "\"Template\"; Text { objectName: \"quickLabel\"; text: parent.source } }", QUrl());
    QQuickItem* quickRoot = qobject_cast<QQuickItem*>(quickComponent.create());
    bool quickSource = quickRoot != nullptr;
    if (quickRoot) {
        QObject* quickLabel = quickRoot->findChild<QObject*>(QStringLiteral("quickLabel"));
        quickSource = quickLabel &&
            quickLabel->property("text").toString() == QStringLiteral("Template");
        toggleTranslation();
        quickSource = quickSource && quickLabel->property("text").toString() ==
            QStringLiteral("Template");
        quickRoot->setProperty("source", QStringLiteral("Custom"));
        quickSource = quickSource && quickLabel->property("text").toString() ==
            QStringLiteral("Custom");
        toggleTranslation();
        quickSource = quickSource && quickLabel->property("text").toString() ==
            QStringLiteral("Custom");
        delete quickRoot;
    }
    g_enabled = true;
    std::cout << (quickSource ? "Qt Quick host binding unchanged PASS\n" :
                                "Qt Quick host binding unchanged FAIL\n");    auto* importImage = static_cast<unsigned char*>(
        VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    bool importBatch = importImage != nullptr;
    if (importImage) {
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(importImage);
        dos->e_magic = IMAGE_DOS_SIGNATURE; dos->e_lfanew = 128;
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(importImage + 128);
        nt->Signature = IMAGE_NT_SIGNATURE;
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress = 512;
        auto* descriptor = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(importImage + 512);
        descriptor->Name = 768; descriptor->FirstThunk = 1024;
        strcpy_s(reinterpret_cast<char*>(importImage + 768), 4096 - 768, "Qt5Gui.dll");
        auto* imports = reinterpret_cast<IMAGE_THUNK_DATA*>(importImage + 1024);
        const auto drawOriginal = reinterpret_cast<ULONG_PTR>(GetProcAddress(
            GetModuleHandleW(L"Qt5Gui.dll"),
            "?drawText@QPainter@@QEAAXAEBVQPoint@@AEBVQString@@@Z"));
        imports[0].u1.Function = drawOriginal;
        imports[1].u1.Function = reinterpret_cast<ULONG_PTR>(&hookedDrawXY);
        std::unordered_map<void*, void*> targets{
            {reinterpret_cast<void*>(drawOriginal), (void*)&hookedDrawPoint}};
        patchModuleImports(reinterpret_cast<HMODULE>(importImage), targets);
        importBatch = drawOriginal &&
            imports[0].u1.Function == reinterpret_cast<ULONG_PTR>(&hookedDrawPoint) &&
            imports[1].u1.Function == reinterpret_cast<ULONG_PTR>(&hookedDrawXY);
        VirtualFree(importImage, 0, MEM_RELEASE);
    }
    std::cout << (importBatch ? "draw-only import patch PASS\n" :
                                "draw-only import patch FAIL\n");    const bool dynamicMessages =
        translatedUncached(QStringLiteral("Item tally : 2 packs and 37 items.")) ==
            QStringLiteral("共 2 个内容包，37 个资源。") &&
        translatedUncached(QStringLiteral("VRam Consumption (MB):134 MB")) ==
            QStringLiteral("显存占用（MB）：134 MB") &&
        translatedUncached(QStringLiteral("Sign Out (test-user)")) ==
            QStringLiteral("退出登录 (test-user)") &&
        translatedUncached(QStringLiteral("Total : 11.ccProject")).isEmpty();
    std::cout << (dynamicMessages ? "content dynamic messages PASS\n" : "content dynamic messages FAIL\n");
    g_translations["A wrapped panel instruction"] = QStringLiteral("面板中的换行说明").toUtf8().toStdString();
    QLabel wrapped(QStringLiteral("A wrapped panel instruction"));
    wrapped.setWordWrap(true);
    wrapped.setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    wrapped.setStyleSheet(QStringLiteral("background:white;color:black;"));
    wrapped.resize(230, 70);
    wrapped.show();
    g_enabled = false;
    const QImage wrappedEnglish = wrapped.grab().toImage();
    g_enabled = true;
    const QImage wrappedChinese = wrapped.grab().toImage();
    const bool wrappedDisplay = wrappedEnglish != wrappedChinese &&
        wrapped.text() == QStringLiteral("A wrapped panel instruction");
    std::cout << (wrappedDisplay ? "wrapped panel label PASS\n" : "wrapped panel label FAIL\n");
    TranslatorFilter filter;
    bool shortcutPriority = true;
    for (const int functionKey : {Qt::Key_F5, Qt::Key_F6, Qt::Key_F7, Qt::Key_F12, Qt::Key_F24}) {
        g_toggleKey = functionKey;
        QKeyEvent event(QEvent::ShortcutOverride, functionKey, Qt::NoModifier);
        shortcutPriority = shortcutPriority && filter.eventFilter(&main, &event) && event.isAccepted();
    }
    QKeyEvent captureShortcut(QEvent::ShortcutOverride, Qt::Key_AsciiTilde, Qt::ShiftModifier);
    QKeyEvent unrelatedShortcut(QEvent::ShortcutOverride, Qt::Key_AsciiTilde,
        Qt::ShiftModifier | Qt::ControlModifier);
    shortcutPriority = shortcutPriority && filter.eventFilter(&main, &captureShortcut) &&
        captureShortcut.isAccepted() && !filter.eventFilter(&main, &unrelatedShortcut);
    g_toggleKey = ChineseHotkeyConfig::defaultKey;
    std::cout << (shortcutPriority ? "shortcut priority PASS\n" : "shortcut priority FAIL\n");

    g_translations["Project"] = QStringLiteral("工程").toUtf8().toStdString();
    g_translations["Projection"] = QStringLiteral("投影").toUtf8().toStdString();
    g_sortedKeys.emplace_back("project", "Project");
    g_sortedKeys.emplace_back("projection", "Projection");
    std::sort(g_sortedKeys.begin(), g_sortedKeys.end());
    const bool ambiguousElision = translateElidedUncached(QStringLiteral("Proje…")).isEmpty();
    std::cout << (ambiguousElision ? "ambiguous elision PASS\n" : "ambiguous elision FAIL\n");

    QMenuBar trigger;
    DeletePeerOnStyleChange deletion;
    deletion.peer = new QWidget;
    trigger.installEventFilter(&deletion);
    toggleTranslation();
    const bool callbackLifetime = !deletion.peer;
    g_enabled = true;
    std::cout << (callbackLifetime ? "callback object lifetime PASS\n" : "callback object lifetime FAIL\n");

    QListView customView;
    auto* hostDelegate = new HostEditorDelegate(&customView);
    customView.setItemDelegate(hostDelegate);
    applyWidget(&customView);
    QWidget* editor = customView.itemDelegate()->createEditor(&customView,
        QStyleOptionViewItem(), QModelIndex());
    const bool customDelegate = customView.itemDelegate() == hostDelegate &&
        editor && editor->objectName() == QStringLiteral("hostEditor");
    delete editor;
    QListView stockView;
    applyWidget(&stockView);
    const bool delegateCompatibility = customDelegate &&
        dynamic_cast<TranslateDelegate*>(stockView.itemDelegate());
    std::cout << (delegateCompatibility ? "host custom editor preservation PASS\n" : "host custom editor preservation FAIL\n");

    delete main.menuBar();
    main.setObjectName(QStringLiteral("RetiredMainWindow"));
    g_enabled = false;
    QMainWindow late;
    late.setObjectName(QStringLiteral("MainWindow"));
    late.menuBar()->setObjectName(QStringLiteral("menubar"));
    late.menuBar()->addMenu(QStringLiteral("Help"));
    app.processEvents();
    const bool englishLifecycle = g_authorLinkBar == late.menuBar() && g_langAction && g_authorAction;
    g_enabled = true;
    std::cout << (englishLifecycle ? "English mode menu lifecycle PASS\n" : "English mode menu lifecycle FAIL\n");
    return ok && actionActivation && sourceMetrics && paddedWidth && hotkeyLayout && comboPopup && menuHover &&
        lazyCombo && nativeCombo && alignment && nativeAlignment && quickSource && importBatch &&
           dynamicMessages && wrappedDisplay &&
           shortcutPriority && ambiguousElision && callbackLifetime && delegateCompatibility && englishLifecycle ? 0 : 1;
}
