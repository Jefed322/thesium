#pragma once

#include <QByteArray>
#include <QtGlobal>
#include <QString>

namespace paper::update {

/** Auto-update manifest entry, see packaging/windows/generate_update_manifest.ps1. */
struct UpdateInfo {
    QString version;
    QString channel;
    QString releaseDate;
    QString downloadUrl;
    QString sha256;
    qint64 size = 0;
    QString notes;

    /** A manifest is usable when it carries a non-empty version. */
    bool isValid() const;

    /** Tolerant JSON parsing: version is mandatory, all other fields are optional. */
    static UpdateInfo fromJson(const QByteArray& json, QString* error = nullptr);
};

/** Result of a verified download. */
struct DownloadResult {
    bool ok = false;
    QString filePath;
    QString error;
};

/** Checks for updates and downloads a verified release package. */
class UpdateChecker {
public:
    explicit UpdateChecker(QString cacheDir = {});

    /** Synchronous GET of a manifest URL; returns an invalid UpdateInfo on failure. */
    UpdateInfo check(const QString& manifestUrl, QString* error = nullptr);

    /** true when candidate is a higher semantic version than current. */
    static bool isNewer(const QString& candidate, const QString& current);

    /** GET the package into cacheDir, verify SHA-256 (and size when given). */
    DownloadResult download(const QString& url, const QString& expectedSha256,
                            const QString& suggestedName = {}, qint64 expectedSize = 0);

    /** Lowercase hex SHA-256 of a file; empty string when the file cannot be read. */
    static QString verifyFileSha256(const QString& path);

    /** Hand the downloaded file to the OS shell (no silent install). */
    static bool install(const QString& downloadedPath, QString* error = nullptr);

private:
    QString cacheDir_;
};

} // namespace paper::update
