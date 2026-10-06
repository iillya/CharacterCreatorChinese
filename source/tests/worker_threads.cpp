#include "../hook.cpp"
#include <QtCore/QThreadPool>
#include <QtCore/QRunnable>
#include <QtGui/QImage>
#include <iostream>
#include <thread>

using CurrentQtThread = void* (__cdecl*)();
static CurrentQtThread currentQtThread = nullptr;
static std::atomic<unsigned> qtThreadQueries{0};
class PaintTask final : public QRunnable {
    std::function<void()> work_;
public:
    explicit PaintTask(std::function<void()> work) : work_(std::move(work)) {}
    void run() override { work_(); }
};
static void* __cdecl countQtThreadQuery() {
    ++qtThreadQueries;
    return currentQtThread();
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    g_guiThreadId.store(GetCurrentThreadId());
    g_translations["File"] = QStringLiteral("文件").toUtf8().toStdString();
    currentQtThread = reinterpret_cast<CurrentQtThread>(GetProcAddress(
        GetModuleHandleW(L"Qt5Core.dll"), "?currentThread@QThread@@SAPEAV1@XZ"));
    if (!currentQtThread) return 2;
    patchModuleImports(GetModuleHandleW(nullptr),
        {{reinterpret_cast<void*>(currentQtThread), reinterpret_cast<void*>(&countQtThreadQuery)}});
    // Record calls originating in the localization layer, not Qt's own worker
    // machinery. Even rejecting a native worker must not adopt it into Qt.
    std::atomic<bool> passed{true};
    std::vector<std::thread> nativeWorkers;
    for (int i = 0; i < 32; ++i) {
        nativeWorkers.emplace_back([&] {
            for (int j = 0; j < 64; ++j) {
                if (!translatePaint(nullptr, QStringLiteral("File")).isEmpty() ||
                    drawPaddedButtonText(nullptr, QStringLiteral("File") + QString(60, QLatin1Char(' ')), {}))
                    passed = false;
            }
        });
    }
    for (auto& worker : nativeWorkers) worker.join();
    const unsigned nativeQueries = qtThreadQueries.load();
    const bool guiLookup = translated(QStringLiteral("File")) == QStringLiteral("文件") &&
        translatePaint(nullptr, QStringLiteral("File")).isEmpty();
    qtThreadQueries = 0;
    installDrawTextHooks();
    const QFont font(QStringLiteral("Microsoft YaHei"), 12);
    const int sourceWidth = QFontMetrics(font).horizontalAdvance(QStringLiteral("File"));
    QThreadPool pool;
    pool.setMaxThreadCount(16);
    pool.setExpiryTimeout(0);
    for (int round = 0; round < 12; ++round) {
        for (int i = 0; i < 64; ++i) {
            pool.start(new PaintTask([&, font] {
                const QFontMetrics metrics(font);
                const QString text = QStringLiteral("File");
                if (metrics.horizontalAdvance(text) != sourceWidth) passed = false;
                QImage image(150, 32, QImage::Format_ARGB32_Premultiplied);
                image.fill(Qt::black);
                QPainter painter(&image);
                painter.setFont(font);
                painter.drawText(image.rect(), Qt::AlignLeft, text);
            }));
        }
        if (!pool.waitForDone(15000)) return 3;
    }
    const unsigned poolQueries = qtThreadQueries.load();
    std::cout << "Qt " << qVersion() << ": native worker Qt-thread queries=" << nativeQueries
              << ", pool worker queries=" << poolQueries << ", thread-pool expiry/paint="
              << (passed && guiLookup ? "PASS" : "FAIL") << '\n';
    passed = passed && nativeQueries == 0 && poolQueries == 0;
    g_guiThreadId = 0;
    passed = passed && translatePaint(nullptr, QStringLiteral("File")).isEmpty();
    return passed && guiLookup ? 0 : 1;
}
