// Exercise native Qt rendering through the released DLL, without including
// hook.cpp or replacing any drawing function with a test stub.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <QtCore/QElapsedTimer>
#include <QtCore/QThread>
#include <QtGui/QPainter>
#include <QtGui/QImage>
#include <QtWidgets/QApplication>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMenu>
#include <QtWidgets/QAction>
#include <cstdio>

class PaintProbe final : public QWidget {
public:
    QString text;
    int mode = 0;
    int flags = 0;
    bool clipped = false;
    QRectF bounds;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::white);
        painter.setPen(Qt::black);
        if (clipped) painter.setClipRect(QRect(13, 9, 28, 22));
        const QRect target(4, 5, clipped ? 42 : 170, 65);
        if (mode == 0) {
            QRect actual;
            painter.drawText(target, flags, text, &actual);
            bounds = actual;
        } else if (mode == 1) {
            painter.drawText(QRectF(target), flags, text, &bounds);
        } else {
            QRect actual;
            painter.drawText(target.x(), target.y(), target.width(), target.height(), flags, text, &actual);
            bounds = actual;
        }
    }
};

int main(int argc, char** argv) {
    if (argc != 4) return 2;
    const QString dllPath = QString::fromLocal8Bit(argv[1]);
    const QString lifecycle = QString::fromLocal8Bit(argv[2]);
    const int delay = QString::fromLocal8Bit(argv[3]).toInt();
    HMODULE module = nullptr;
    if (lifecycle == QLatin1String("early") || lifecycle == QLatin1String("noapp")) {
        module = LoadLibraryW(reinterpret_cast<LPCWSTR>(dllPath.utf16()));
        if (!module) return 3;
        Sleep(static_cast<DWORD>(delay));
        if (lifecycle == QLatin1String("noapp")) {
            std::puts("PASS no QApplication process shutdown");
            return 0;
        }
    }
    int result = 0;
    {
        QApplication app(argc, argv);
        if (!module) module = LoadLibraryW(reinterpret_cast<LPCWSTR>(dllPath.utf16()));
        if (!module) return 4;
        if (lifecycle == QLatin1String("shutdown")) {
            Sleep(static_cast<DWORD>(delay));
        } else {
            QMainWindow main;
            main.setObjectName(QStringLiteral("MainWindow"));
            main.menuBar()->setObjectName(QStringLiteral("menubar"));
            main.menuBar()->addMenu(QStringLiteral("Help"));
            main.show();
            QElapsedTimer timer;
            timer.start();
            while (!main.findChild<QAction*>(QStringLiteral("charactercreator_lang")) && timer.elapsed() < 10000) {
                app.processEvents();
                QThread::msleep(10);
            }
            if (!main.findChild<QAction*>(QStringLiteral("charactercreator_lang"))) return 5;
            const QString sources[] = {QStringLiteral("Template"), QStringLiteral("Check for Update"), QStringLiteral("Save Project")};
            const QString chinese[] = {QStringLiteral("预设"), QStringLiteral("检查更新"), QStringLiteral("保存工程")};
            const QString fonts[] = {QStringLiteral("Segoe UI"), QStringLiteral("Verdana"), QStringLiteral("Microsoft YaHei")};
            const int sizes[] = {9, 14, 22};
            const int flags[] = {Qt::AlignLeft | Qt::AlignVCenter, Qt::AlignRight | Qt::TextWordWrap, Qt::AlignHCenter | Qt::TextWordWrap};
            int cases = 0;
            for (const auto& font : fonts) for (int size : sizes)
                for (int flag : flags) for (int mode = 0; mode < 3; ++mode)
                    for (int source = 0; source < 3; ++source) for (bool clipped : {false, true}) {
                        PaintProbe translated;
                        PaintProbe reference;
                        for (PaintProbe* widget : {&translated, &reference}) {
                            widget->setFont(QFont(font, size));
                            widget->resize(190, 90);
                            widget->mode = mode;
                            widget->flags = flag;
                            widget->clipped = clipped;
                            widget->show();
                        }
                        translated.text = sources[source];
                        reference.text = chinese[source];
                        const QImage actual = translated.grab().toImage();
                        const QImage expected = reference.grab().toImage();
                        if (actual != expected || translated.bounds != reference.bounds || translated.text != sources[source]) {
                            std::fprintf(stderr, "FAIL case=%d source=%d mode=%d size=%d clip=%d pixels=%d bounds=%d actual=%.2f,%.2f expected=%.2f,%.2f\n",
                                cases, source, mode, size, clipped, actual == expected, translated.bounds == reference.bounds,
                                translated.bounds.width(), translated.bounds.height(), reference.bounds.width(), reference.bounds.height());
                            return 6;
                        }
                        ++cases;
                    }
            std::printf("PASS native drawing/bounds/source %d cases Qt %s DPR %.2f lifecycle=%s\n",
                cases, qVersion(), main.devicePixelRatioF(), qPrintable(lifecycle));
            const bool retained = FreeLibrary(module) && GetModuleHandleW(L"CharacterCreatorChineseHook.dll") == module;
            if (!retained) return 7;
        }
    }
    // Keep the process alive briefly after QApplication destruction to expose
    // workers/callbacks using a destroyed application rather than just exiting.
    Sleep(250);
    std::puts("PASS QApplication destruction and process shutdown");
    return result;
}
