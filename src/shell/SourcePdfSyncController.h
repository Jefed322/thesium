#pragma once

#include <QObject>
#include <QTimer>

class QPlainTextEdit;

namespace paper {

class PdfPreview;
class SyncTexParser;

/**
 * 源码 <-> PDF 语义级同步：源码可见区中位行 -> SyncTeX 正向定位 PDF；
 * PDF 点击 -> 已有 sourceLocationRequested 信号 -> 源码设光标并滚动。
 * SyncTeX 是离散点映射，因此同步为“行 <-> 页/坐标”的语义级同步，非像素级锁定。
 */
class SourcePdfSyncController : public QObject {
    Q_OBJECT

public:
    explicit SourcePdfSyncController(QPlainTextEdit* source,
                                     PdfPreview* pdf,
                                     SyncTexParser* synctex,
                                     QObject* parent = nullptr);

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }
    void setSyncTex(SyncTexParser* parser) { m_synctex = parser; }

private slots:
    void onSourceCursorOrScroll();
    void onSourceLocationRequested(int line, int column);
    void onPdfScrollChanged(int page);
    void flushPendingSourceSync();

private:
    int visibleMiddleLine() const;
    void jumpSourceToLine(int line, int column);

    QPlainTextEdit* m_source = nullptr;
    PdfPreview* m_pdf = nullptr;
    SyncTexParser* m_synctex = nullptr;
    QTimer m_debounce;
    bool m_enabled = true;
    bool m_applying = false;
    int m_pendingLine = 0;
};

} // namespace paper
