#include <QtGui/QFontMetrics>

// Loaded after hook initialization to verify event-triggered import patching.
extern "C" __declspec(dllexport) int lateAdvance(const QFontMetrics* metrics,
                                                const QString& text) {
    return metrics->horizontalAdvance(text);
}
