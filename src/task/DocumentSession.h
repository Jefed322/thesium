#pragma once

#include <QString>

#include <DocumentModel.h>
#include <BiProjectionController.h>

#include <memory>

namespace paper {
namespace task {

/**
 * 一个已打开文档的独立会话：拥有自己的 DocumentModel 与双模式控制器，
 * 不与其他标签页共享编辑状态。source 仍是唯一真相。
 */
class DocumentSession {
public:
    DocumentSession(int id, const QString& path, const QString& kind = QString());
    ~DocumentSession();

    DocumentSession(const DocumentSession&) = delete;
    DocumentSession& operator=(const DocumentSession&) = delete;

    int id() const { return m_id; }
    QString path() const { return m_path; }
    QString kind() const { return m_kind; }
    QString displayName() const;

    paper::DocumentModel* model() const { return m_model.get(); }
    paper::BiProjectionController* controller() const { return m_controller.get(); }

    bool setSource(const QString& source);
    QString source() const;
    /** 从磁盘重新载入（丢弃未保存修改），空文件使用最小默认源码。 */
    bool reload(QString* error = nullptr);
    /** 写回磁盘并清除脏标记。 */
    bool save(QString* error = nullptr);

    void setDirty(bool dirty) { m_dirty = dirty; }
    bool isDirty() const { return m_dirty; }

    QString pdfPath() const { return m_pdfPath; }
    void setPdfPath(const QString& path) { m_pdfPath = path; }
    QString synctexPath() const { return m_synctexPath; }
    void setSynctexPath(const QString& path) { m_synctexPath = path; }
    QString logPath() const { return m_logPath; }
    void setLogPath(const QString& path) { m_logPath = path; }
    QString workDir() const { return m_workDir; }
    void setWorkDir(const QString& dir) { m_workDir = dir; }

    qint64 lastUsedMs() const { return m_lastUsedMs; }
    void touch();

    static QString detectKind(const QString& path);
    static QString minimumSource();

private:
    int m_id = 0;
    QString m_path;
    QString m_kind;
    std::unique_ptr<paper::DocumentModel> m_model;
    std::unique_ptr<paper::BiProjectionController> m_controller;
    bool m_dirty = false;
    QString m_pdfPath;
    QString m_synctexPath;
    QString m_logPath;
    QString m_workDir;
    qint64 m_lastUsedMs = 0;
};

} // namespace task
} // namespace paper
