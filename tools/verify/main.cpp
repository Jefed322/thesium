// PaperStudio v4.1 真实联调验证工具
// 用途：在真实 WebDAV / S3 / Local / 更新托管上逐项验证 v4.0 实现的后端链路。
// 设计原则：复用产品代码（paper_sync / paper_update），不在此重新实现协议。
// 退出码：0 = 全部通过；1 = 存在失败项；2 = 参数错误。

#include "LocalSyncProvider.h"
#include "S3SyncProvider.h"
#include "SyncProvider.h"
#include "UpdateChecker.h"
#include "WebDAVSyncProvider.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <QTimer>
#include <QUuid>

namespace {

struct CheckResult {
    QString name;
    bool ok = false;
    bool skipped = false;
    QString detail;
    qint64 elapsedMs = 0;
};

class Reporter {
public:
    void add(const QString& name, bool ok, const QString& detail, qint64 ms,
             bool skipped = false) {
        CheckResult r;
        r.name = name;
        r.ok = ok;
        r.skipped = skipped;
        r.detail = detail;
        r.elapsedMs = ms;
        results_.append(r);
    }

    int failCount() const {
        int n = 0;
        for (const CheckResult& r : results_) {
            if (!r.ok && !r.skipped) ++n;
        }
        return n;
    }

    int skipCount() const {
        int n = 0;
        for (const CheckResult& r : results_) {
            if (r.skipped) ++n;
        }
        return n;
    }

    QJsonObject toJson(const QString& backend, const QString& target) const {
        QJsonArray checks;
        for (const CheckResult& r : results_) {
            QJsonObject o;
            o.insert(QStringLiteral("name"), r.name);
            o.insert(QStringLiteral("status"),
                     r.skipped ? QStringLiteral("SKIP")
                               : (r.ok ? QStringLiteral("PASS") : QStringLiteral("FAIL")));
            o.insert(QStringLiteral("detail"), r.detail);
            o.insert(QStringLiteral("elapsedMs"), r.elapsedMs);
            checks.append(o);
        }
        QJsonObject root;
        root.insert(QStringLiteral("backend"), backend);
        root.insert(QStringLiteral("target"), target);
        root.insert(QStringLiteral("checks"), checks);
        root.insert(QStringLiteral("passed"), results_.size() - failCount() - skipCount());
        root.insert(QStringLiteral("failed"), failCount());
        root.insert(QStringLiteral("skipped"), skipCount());
        return root;
    }

    void printText(QTextStream& out, const QString& backend, const QString& target) const {
        out << QStringLiteral("=== PaperStudio 联调验证：%1 ===\n").arg(backend);
        out << QStringLiteral("目标：%1\n").arg(target.isEmpty() ? QStringLiteral("(无)") : target);
        for (const CheckResult& r : results_) {
            const QString status = r.skipped ? QStringLiteral("SKIP")
                                             : (r.ok ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
            out << QStringLiteral("[%1] %2 (%3ms) %4\n")
                       .arg(status, r.name)
                       .arg(r.elapsedMs)
                       .arg(r.detail);
        }
        out << QStringLiteral("---- %1 项通过 / %2 项失败 / %3 项跳过 ----\n")
                   .arg(results_.size() - failCount() - skipCount())
                   .arg(failCount())
                   .arg(skipCount());
    }

private:
    QVector<CheckResult> results_;
};

template <typename Fn>
void runCheck(Reporter& reporter, const QString& name, Fn fn) {
    QElapsedTimer timer;
    timer.start();
    const auto result = fn();  // QPair<bool, QString>
    reporter.add(name, result.first, result.second, timer.elapsed());
}

QString envOr(const QCommandLineParser& parser, const char* option, const char* envName) {
    if (parser.isSet(option)) return parser.value(option);
    return QString::fromLocal8Bit(qgetenv(envName));
}

int usageError(QTextStream& err, const QString& message) {
    err << QStringLiteral("参数错误：%1\n使用 --help 查看用法。\n").arg(message);
    return 2;
}

void verifyProvider(paper::sync::SyncProvider& provider, Reporter& reporter,
                    const QString& probePath, bool probeWrite) {
    runCheck(reporter, QStringLiteral("ping"), [&provider]() {
        const bool ok = provider.ping();
        return QPair<bool, QString>(ok, ok ? QStringLiteral("后端可达")
                                           : QStringLiteral("后端不可达"));
    });
    if (reporter.failCount() > 0) return;

    if (!probeWrite) {
        runCheck(reporter, QStringLiteral("list(只读枚举)"), [&]() {
            const auto files = provider.list();
            return QPair<bool, QString>(true,
                                        QStringLiteral("只读模式，枚举到 %1 个对象").arg(files.size()));
        });
        reporter.add(QStringLiteral("put/has/fetch/remove 写入检查"), false,
                     QStringLiteral("--no-probe-write，跳过全部写入类检查"), 0, true);
        return;
    }

    const QByteArray payload = QByteArray("PaperStudio verify probe\n")
        + QByteArray::number(QDateTime::currentMSecsSinceEpoch());
    const QString path = probePath.isEmpty()
        ? QStringLiteral("paperstudio-verify/%1.txt")
              .arg(QUuid::createUuid().toString(QUuid::WithoutBraces))
        : probePath;

    runCheck(reporter, QStringLiteral("put(新建探测文件)"), [&]() {
        const auto result = provider.put(path, payload, -1);
        return QPair<bool, QString>(result.ok,
                                    result.ok ? QStringLiteral("已写入 %1").arg(path)
                                              : result.message);
    });
    if (reporter.failCount() > 0) return;

    runCheck(reporter, QStringLiteral("has(存在性)"), [&]() {
        const bool ok = provider.has(path);
        return QPair<bool, QString>(ok, ok ? QStringLiteral("存在") : QStringLiteral("未找到"));
    });

    runCheck(reporter, QStringLiteral("fetch(内容一致)"), [&]() {
        const auto file = provider.fetch(path);
        const bool ok = file.content == payload;
        return QPair<bool, QString>(ok, ok ? QStringLiteral("内容一致，%1 字节").arg(payload.size())
                                           : QStringLiteral("内容不一致或路径为空"));
    });

    runCheck(reporter, QStringLiteral("list(枚举包含)"), [&]() {
        const auto files = provider.list();
        bool found = false;
        for (const auto& f : files) {
            if (f.path == path) { found = true; break; }
        }
        return QPair<bool, QString>(found, found ? QStringLiteral("枚举到 %1").arg(path)
                                                 : QStringLiteral("枚举结果中缺少 %1").arg(path));
    });

    if (probeWrite) {
        const auto current = provider.fetch(path);
        if (current.revision > 0) {
            runCheck(reporter, QStringLiteral("put(正确 revision 乐观写)"), [&]() {
                const QByteArray updated = payload + QByteArray("\nupdate-1");
                const auto result = provider.put(path, updated, current.revision);
                return QPair<bool, QString>(result.ok, result.ok ? QStringLiteral("乐观写成功")
                                                                : result.message);
            });
            runCheck(reporter, QStringLiteral("put(错误 revision 应冲突)"), [&]() {
                const auto result = provider.put(path, QByteArray("should-be-rejected"),
                                                 current.revision + 100000);
                const bool ok = !result.ok && result.message.contains(QStringLiteral("conflict"),
                                                                      Qt::CaseInsensitive);
                return QPair<bool, QString>(ok, ok ? QStringLiteral("按预期拒绝")
                                                   : QStringLiteral("未按预期拒绝：%1").arg(result.message));
            });
        } else {
            reporter.add(QStringLiteral("put(revision 乐观锁)"), false,
                         QStringLiteral("服务端未提供可解析 revision，跳过乐观锁检查"), 0, true);
        }
    }

    runCheck(reporter, QStringLiteral("remove(清理探测文件)"), [&]() {
        const bool ok = provider.remove(path);
        return QPair<bool, QString>(ok, ok ? QStringLiteral("已删除") : QStringLiteral("删除失败"));
    });
    runCheck(reporter, QStringLiteral("has(删除后不存在)"), [&]() {
        const bool ok = !provider.has(path);
        return QPair<bool, QString>(ok, ok ? QStringLiteral("已不存在")
                                           : QStringLiteral("仍然存在"));
    });
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("PaperStudio Verify"));
    QCoreApplication::setApplicationVersion(QStringLiteral("4.1.0"));

    QTextStream out(stdout);
    out.setEncoding(QStringConverter::Utf8);
    QTextStream err(stderr);
    err.setEncoding(QStringConverter::Utf8);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "PaperStudio v4.1 真实联调验证工具：WebDAV / S3 / Local / Update"));
    parser.addHelpOption();
    parser.addVersionOption();

    parser.addOption({{"b", "backend"}, QStringLiteral("后端：local|webdav|s3|update"), QStringLiteral("NAME"), QStringLiteral("local")});
    parser.addOption({"dir", QStringLiteral("local 后端根目录"), QStringLiteral("PATH")});
    parser.addOption({"url", QStringLiteral("WebDAV 根 URL（或环境变量 PAPERSTUDIO_WEBDAV_URL）"), QStringLiteral("URL")});
    parser.addOption({"user", QStringLiteral("WebDAV 用户名（或 PAPERSTUDIO_WEBDAV_USER）"), QStringLiteral("USER")});
    parser.addOption({"password", QStringLiteral("WebDAV 密码（建议用 PAPERSTUDIO_WEBDAV_PASSWORD 环境变量）"), QStringLiteral("PWD")});
    parser.addOption({"token", QStringLiteral("Bearer Token（或 PAPERSTUDIO_WEBDAV_TOKEN / PAPERSTUDIO_COLLAB_TOKEN）"), QStringLiteral("TOKEN")});
    parser.addOption({"endpoint", QStringLiteral("S3 端点（或 PAPERSTUDIO_S3_ENDPOINT）"), QStringLiteral("URL")});
    parser.addOption({"bucket", QStringLiteral("S3 Bucket（或 PAPERSTUDIO_S3_BUCKET）"), QStringLiteral("NAME")});
    parser.addOption({"region", QStringLiteral("S3 Region（或 PAPERSTUDIO_S3_REGION）"), QStringLiteral("NAME"), QStringLiteral("us-east-1")});
    parser.addOption({"access-key", QStringLiteral("S3 AccessKey（或 PAPERSTUDIO_S3_ACCESS_KEY）"), QStringLiteral("KEY")});
    parser.addOption({"secret-key", QStringLiteral("S3 SecretKey（建议用 PAPERSTUDIO_S3_SECRET_KEY 环境变量）"), QStringLiteral("KEY")});
    parser.addOption({"session-token", QStringLiteral("S3 STS Token（或 PAPERSTUDIO_S3_SESSION_TOKEN）"), QStringLiteral("TOKEN")});
    parser.addOption({"prefix", QStringLiteral("S3 对象键前缀（或 PAPERSTUDIO_S3_PREFIX）"), QStringLiteral("PREFIX")});
    parser.addOption({"virtual-host", QStringLiteral("S3 使用 virtual-hosted 风格（默认 path-style）")});
    parser.addOption({"manifest-url", QStringLiteral("更新清单 URL（或 PAPERSTUDIO_UPDATE_MANIFEST_URL）"), QStringLiteral("URL")});
    parser.addOption({"download", QStringLiteral("更新模式下实际下载并校验 ZIP")});
    parser.addOption({"probe-path", QStringLiteral("指定探测文件路径（默认自动生成并清理）"), QStringLiteral("PATH")});
    parser.addOption({"no-probe-write", QStringLiteral("只做读检查，不写探测文件")});
    parser.addOption({"insecure", QStringLiteral("忽略 TLS 证书错误（仅用于自签名测试环境）")});
    parser.addOption({"timeout-ms", QStringLiteral("请求超时（毫秒），默认 15000"), QStringLiteral("MS"), QStringLiteral("15000")});
    parser.addOption({"json", QStringLiteral("输出 JSON 报告")});

    parser.process(app);

    const QString backend = parser.value(QStringLiteral("backend")).trimmed().toLower();
    const bool json = parser.isSet(QStringLiteral("json"));
    const bool insecure = parser.isSet(QStringLiteral("insecure"));
    const int timeoutMs = parser.value(QStringLiteral("timeout-ms")).toInt();
    const bool probeWrite = !parser.isSet(QStringLiteral("no-probe-write"));
    const QString probePath = parser.value(QStringLiteral("probe-path"));

    Reporter reporter;
    QString target;

    if (backend == QStringLiteral("local")) {
        target = envOr(parser, "dir", "PAPERSTUDIO_SYNC_ROOT");
        if (target.isEmpty()) return usageError(err, QStringLiteral("local 后端需要 --dir 或 PAPERSTUDIO_SYNC_ROOT"));
        paper::sync::LocalSyncProvider provider(target);
        verifyProvider(provider, reporter, probePath, probeWrite);
    } else if (backend == QStringLiteral("webdav")) {
        paper::sync::WebDAVConfig config;
        config.url = envOr(parser, "url", "PAPERSTUDIO_WEBDAV_URL");
        config.username = envOr(parser, "user", "PAPERSTUDIO_WEBDAV_USER");
        config.password = envOr(parser, "password", "PAPERSTUDIO_WEBDAV_PASSWORD");
        config.bearerToken = envOr(parser, "token", "PAPERSTUDIO_WEBDAV_TOKEN");
        config.ignoreSslErrors = insecure;
        config.timeoutMs = timeoutMs > 0 ? timeoutMs : 15000;
        if (config.url.isEmpty()) return usageError(err, QStringLiteral("webdav 后端需要 --url 或 PAPERSTUDIO_WEBDAV_URL"));
        if (config.username.isEmpty() && config.bearerToken.isEmpty())
            return usageError(err, QStringLiteral("webdav 后端需要 --user/--password 或 --token"));
        target = config.url;
        paper::sync::WebDAVSyncProvider provider(config);
        verifyProvider(provider, reporter, probePath, probeWrite);
    } else if (backend == QStringLiteral("s3")) {
        paper::sync::S3Config config;
        config.endpoint = envOr(parser, "endpoint", "PAPERSTUDIO_S3_ENDPOINT");
        config.bucket = envOr(parser, "bucket", "PAPERSTUDIO_S3_BUCKET");
        config.region = envOr(parser, "region", "PAPERSTUDIO_S3_REGION");
        config.accessKey = envOr(parser, "access-key", "PAPERSTUDIO_S3_ACCESS_KEY");
        config.secretKey = envOr(parser, "secret-key", "PAPERSTUDIO_S3_SECRET_KEY");
        config.sessionToken = envOr(parser, "session-token", "PAPERSTUDIO_S3_SESSION_TOKEN");
        config.prefix = envOr(parser, "prefix", "PAPERSTUDIO_S3_PREFIX");
        config.usePathStyle = !parser.isSet(QStringLiteral("virtual-host"));
        config.ignoreSslErrors = insecure;
        config.timeoutMs = timeoutMs > 0 ? timeoutMs : 15000;
        if (config.endpoint.isEmpty() || config.bucket.isEmpty() || config.accessKey.isEmpty() || config.secretKey.isEmpty())
            return usageError(err, QStringLiteral("s3 后端需要 endpoint/bucket/access-key/secret-key"));
        if (config.region.isEmpty()) config.region = QStringLiteral("us-east-1");
        target = QStringLiteral("%1/%2/%3").arg(config.endpoint, config.bucket, config.prefix);
        paper::sync::S3SyncProvider provider(config);
        verifyProvider(provider, reporter, probePath, probeWrite);
    } else if (backend == QStringLiteral("update")) {
        QString manifestUrl = envOr(parser, "manifest-url", "PAPERSTUDIO_UPDATE_MANIFEST_URL");
        if (manifestUrl.isEmpty()) return usageError(err, QStringLiteral("update 后端需要 --manifest-url 或 PAPERSTUDIO_UPDATE_MANIFEST_URL"));
        target = manifestUrl;
        paper::update::UpdateChecker checker;
        QString error;
        runCheck(reporter, QStringLiteral("check(读取更新清单)"), [&]() {
            const auto info = checker.check(manifestUrl, &error);
            const bool ok = info.isValid();
            return QPair<bool, QString>(ok, ok ? QStringLiteral("版本 %1，%2 字节")
                                                     .arg(info.version).arg(info.size)
                                                   : (error.isEmpty() ? QStringLiteral("清单无效") : error));
        });
        if (reporter.failCount() == 0 && parser.isSet(QStringLiteral("download"))) {
            const auto info = checker.check(manifestUrl);
            runCheck(reporter, QStringLiteral("download(SHA-256 校验)"), [&]() {
                const auto result = checker.download(info.downloadUrl, info.sha256,
                                                     QStringLiteral("verify-download.zip"), info.size);
                return QPair<bool, QString>(result.ok, result.ok ? result.filePath : result.error);
            });
        } else if (parser.isSet(QStringLiteral("download"))) {
            reporter.add(QStringLiteral("download(SHA-256 校验)"), false,
                         QStringLiteral("清单读取失败，跳过下载"), 0, true);
        }
    } else {
        return usageError(err, QStringLiteral("未知后端：%1").arg(backend));
    }

    if (json) {
        out << QJsonDocument(reporter.toJson(backend, target)).toJson(QJsonDocument::Indented);
    } else {
        reporter.printText(out, backend, target);
    }
    out.flush();
    return reporter.failCount() > 0 ? 1 : 0;
}
