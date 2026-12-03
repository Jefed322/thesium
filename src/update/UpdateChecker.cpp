#include "UpdateChecker.h"

#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVersionNumber>

#include <QCryptographicHash>

#include <utility>

namespace paper::update {
namespace {

constexpr int kNetworkTimeoutMs = 30000;
constexpr qint64 kReadChunkSize = 1024 * 1024;

QString normalizeHex(const QString& value) {
    return value.trimmed().toLower();
}

int httpStatus(QNetworkReply* reply) {
    return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

} // namespace

bool UpdateInfo::isValid() const {
    return !version.trimmed().isEmpty();
}

UpdateInfo UpdateInfo::fromJson(const QByteArray& json, QString* error) {
    UpdateInfo info;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (error) *error = QStringLiteral("JSON 解析失败: %1").arg(parseError.errorString());
        return info;
    }
    if (!doc.isObject()) {
        if (error) *error = QStringLiteral("更新清单必须是 JSON 对象");
        return info;
    }

    const QJsonObject obj = doc.object();
    info.version = obj.value(QStringLiteral("version")).toString().trimmed();
    if (info.version.isEmpty()) {
        if (error) *error = QStringLiteral("更新清单缺少必填字段 version");
        return UpdateInfo{};
    }

    const QJsonValue channelValue = obj.value(QStringLiteral("channel"));
    info.channel = channelValue.isString() ? channelValue.toString()
                                           : QStringLiteral("stable");
    info.releaseDate = obj.value(QStringLiteral("releaseDate")).toString();
    info.downloadUrl = obj.value(QStringLiteral("downloadUrl")).toString();
    info.sha256 = normalizeHex(obj.value(QStringLiteral("sha256")).toString());

    const QJsonValue sizeValue = obj.value(QStringLiteral("size"));
    if (sizeValue.isString()) {
        info.size = sizeValue.toString().trimmed().toLongLong();
    } else {
        info.size = static_cast<qint64>(sizeValue.toDouble());
    }
    info.notes = obj.value(QStringLiteral("notes")).toString();
    return info;
}

UpdateChecker::UpdateChecker(QString cacheDir) : cacheDir_(std::move(cacheDir)) {}

UpdateInfo UpdateChecker::check(const QString& manifestUrl, QString* error) {
    const QUrl url(manifestUrl.trimmed());
    if (!url.isValid() || url.isEmpty()) {
        if (error) *error = QStringLiteral("更新清单 URL 无效: %1").arg(manifestUrl);
        return {};
    }

    QNetworkAccessManager nam;
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = nam.get(request);
    if (!reply) {
        if (error) *error = QStringLiteral("无法创建网络请求");
        return {};
    }

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);
    timer.start(kNetworkTimeoutMs);
    loop.exec();
    timer.stop();

    const QByteArray body = reply->readAll();
    const QString networkError = reply->errorString();
    const bool failed = reply->error() != QNetworkReply::NoError;
    const int status = httpStatus(reply);
    reply->deleteLater();

    if (failed) {
        if (error) *error = QStringLiteral("检查更新失败: %1").arg(networkError);
        return {};
    }
    if (status != 0 && (status < 200 || status >= 300)) {
        if (error) *error = QStringLiteral("检查更新失败: HTTP %1").arg(status);
        return {};
    }

    QString parseError;
    const UpdateInfo info = UpdateInfo::fromJson(body, &parseError);
    if (!info.isValid()) {
        if (error) *error = parseError.isEmpty() ? QStringLiteral("更新清单无效") : parseError;
        return {};
    }
    return info;
}

bool UpdateChecker::isNewer(const QString& candidate, const QString& current) {
    const QVersionNumber next = QVersionNumber::fromString(candidate.trimmed());
    const QVersionNumber prev = QVersionNumber::fromString(current.trimmed());
    if (next.isNull() || prev.isNull()) return false;
    return QVersionNumber::compare(next, prev) > 0;
}

DownloadResult UpdateChecker::download(const QString& url, const QString& expectedSha256,
                                       const QString& suggestedName, qint64 expectedSize) {
    DownloadResult result;
    const QUrl remote(url.trimmed());
    if (!remote.isValid() || remote.isEmpty()) {
        result.error = QStringLiteral("下载地址无效: %1").arg(url);
        return result;
    }

    QString dirPath = cacheDir_;
    if (dirPath.isEmpty()) {
        dirPath = QDir(QDir::tempPath()).filePath(QStringLiteral("paperstudio-updates"));
    }
    QDir dir(dirPath);
    if (!dir.mkpath(QStringLiteral("."))) {
        result.error = QStringLiteral("无法创建下载缓存目录: %1").arg(dirPath);
        return result;
    }

    QString name = QFileInfo(suggestedName.trimmed()).fileName();
    if (name.isEmpty() || name == QStringLiteral(".") || name == QStringLiteral("..")) {
        name = QFileInfo(remote.path()).fileName();
    }
    if (name.isEmpty() || name == QStringLiteral(".") || name == QStringLiteral("..")) {
        name = QStringLiteral("update.bin");
    }
    const QString finalPath = dir.filePath(name);

    QSaveFile out(finalPath);
    if (!out.open(QIODevice::WriteOnly)) {
        result.error = QStringLiteral("无法创建临时下载文件: %1").arg(out.errorString());
        return result;
    }

    QNetworkAccessManager nam;
    QNetworkRequest request(remote);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = nam.get(request);
    if (!reply) {
        out.cancelWriting();
        result.error = QStringLiteral("无法创建下载请求");
        return result;
    }

    QCryptographicHash hasher(QCryptographicHash::Sha256);
    qint64 received = 0;
    bool writeFailed = false;
    const auto consume = [&](const QByteArray& chunk) {
        if (chunk.isEmpty()) return;
        hasher.addData(chunk.constData(), chunk.size());
        received += chunk.size();
        if (out.write(chunk) != chunk.size()) writeFailed = true;
    };

    QObject::connect(reply, &QNetworkReply::readyRead, &nam, [&]() {
        consume(reply->readAll());
    });

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);
    timer.start(kNetworkTimeoutMs);
    loop.exec();
    timer.stop();

    // The final chunk may arrive without a separate readyRead signal.
    consume(reply->readAll());

    const QString networkError = reply->errorString();
    const bool networkFailed = reply->error() != QNetworkReply::NoError;
    const int status = httpStatus(reply);
    reply->deleteLater();

    const QString failure = [&]() -> QString {
        if (writeFailed) return QStringLiteral("写入临时文件失败");
        if (networkFailed) return QStringLiteral("下载失败: %1").arg(networkError);
        if (status != 0 && (status < 200 || status >= 300)) {
            return QStringLiteral("下载失败: HTTP %1").arg(status);
        }
        if (expectedSize > 0 && received != expectedSize) {
            return QStringLiteral("文件大小不匹配: 期望 %1, 实际 %2")
                .arg(expectedSize).arg(received);
        }
        if (!expectedSha256.trimmed().isEmpty()) {
            const QString actual = QString::fromLatin1(hasher.result().toHex());
            if (actual != normalizeHex(expectedSha256)) {
                return QStringLiteral("SHA-256 校验失败: 期望 %1, 实际 %2")
                    .arg(normalizeHex(expectedSha256), actual);
            }
        }
        return {};
    }();

    if (!failure.isEmpty()) {
        out.cancelWriting();
        result.error = failure;
        return result;
    }
    if (!out.commit()) {
        result.error = QStringLiteral("保存下载文件失败: %1").arg(out.errorString());
        return result;
    }

    result.ok = true;
    result.filePath = finalPath;
    return result;
}

QString UpdateChecker::verifyFileSha256(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};

    QCryptographicHash hasher(QCryptographicHash::Sha256);
    QByteArray buffer;
    buffer.resize(static_cast<int>(kReadChunkSize));
    qint64 read = 0;
    while ((read = file.read(buffer.data(), buffer.size())) > 0) {
        hasher.addData(buffer.constData(), static_cast<qsizetype>(read));
    }
    if (read < 0) return {};
    return QString::fromLatin1(hasher.result().toHex()).toLower();
}

bool UpdateChecker::install(const QString& downloadedPath, QString* error) {
    const QFileInfo info(downloadedPath);
    if (!info.exists()) {
        if (error) *error = QStringLiteral("待安装文件不存在: %1").arg(downloadedPath);
        return false;
    }

    const QString suffix = info.suffix().toLower();
    QUrl target;
    // v5.0 跨平台：可执行文件交给系统 Shell 打开；压缩包定位到所在目录。
    const bool executablePackage = suffix == QStringLiteral("exe")   // Windows
        || suffix == QStringLiteral("msi")                            // Windows 安装包
        || suffix == QStringLiteral("dmg")                            // macOS 磁盘映像
        || suffix == QStringLiteral("appimage")                       // Linux 便携版
        || info.isExecutable();                                        // 无扩展名的可执行文件
    const bool archivePackage = suffix == QStringLiteral("zip")
        || suffix == QStringLiteral("tar") || suffix == QStringLiteral("gz")
        || suffix == QStringLiteral("xz") || suffix == QStringLiteral("tgz");
    if (executablePackage) {
        target = QUrl::fromLocalFile(info.absoluteFilePath());
    } else if (archivePackage) {
        target = QUrl::fromLocalFile(info.absolutePath());
    } else {
        if (error) *error = QStringLiteral("不支持的更新包类型: %1").arg(suffix);
        return false;
    }

    if (!QDesktopServices::openUrl(target)) {
        if (error) *error = QStringLiteral("无法打开更新包: %1").arg(downloadedPath);
        return false;
    }
    return true;
}

} // namespace paper::update
