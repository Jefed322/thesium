#include "ImportFilter.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>

namespace PaperStudio::Bib {

QJsonObject ImportFilter::toJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), id);
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("format"), static_cast<int>(format));
    QJsonArray arr;
    for (const QString& s : suffixes) arr.append(s);
    obj.insert(QStringLiteral("suffixes"), arr);
    obj.insert(QStringLiteral("note"), note);
    obj.insert(QStringLiteral("fixedBookToJournal"), fixedBookToJournal);
    obj.insert(QStringLiteral("builtIn"), builtIn);
    return obj;
}

ImportFilter ImportFilter::fromJson(const QJsonObject& obj) {
    ImportFilter f;
    f.id = obj.value(QStringLiteral("id")).toString();
    f.name = obj.value(QStringLiteral("name")).toString();
    f.format = static_cast<ReferenceImporter::Format>(obj.value(QStringLiteral("format")).toInt());
    const QJsonArray arr = obj.value(QStringLiteral("suffixes")).toArray();
    for (const QJsonValue& v : arr) f.suffixes << v.toString();
    f.note = obj.value(QStringLiteral("note")).toString();
    f.fixedBookToJournal = obj.value(QStringLiteral("fixedBookToJournal")).toBool();
    f.builtIn = obj.value(QStringLiteral("builtIn")).toBool(true);
    return f;
}

namespace {

QList<ImportFilter> defaultFilters() {
    QList<ImportFilter> out;
    ImportFilter bib;
    bib.id = QStringLiteral("bibtex");
    bib.name = QStringLiteral("BibTeX");
    bib.format = ReferenceImporter::Format::Bib;
    bib.suffixes = {QStringLiteral("bib"), QStringLiteral("bibtex")};
    bib.note = QStringLiteral("标准 BibTeX 文件");
    out << bib;

    ImportFilter enw;
    enw.id = QStringLiteral("endnote-import");
    enw.name = QStringLiteral("EndNote Import");
    enw.format = ReferenceImporter::Format::Enw;
    enw.suffixes = {QStringLiteral("enw"), QStringLiteral("txt")};
    enw.note = QStringLiteral("知网/万方/Google Scholar 导出的 EndNote 题录；%B→%J 修复题名与期刊名混合");
    enw.fixedBookToJournal = true;
    out << enw;

    ImportFilter pubmed;
    pubmed.id = QStringLiteral("pubmed-nlm");
    pubmed.name = QStringLiteral("PubMed (NLM)");
    pubmed.format = ReferenceImporter::Format::Nbib;
    pubmed.suffixes = {QStringLiteral("nbib"), QStringLiteral("nlm")};
    pubmed.note = QStringLiteral("PubMed 导出的 nbib 题录");
    out << pubmed;

    ImportFilter wos;
    wos.id = QStringLiteral("wos-ciw");
    wos.name = QStringLiteral("Web of Science");
    wos.format = ReferenceImporter::Format::Ciw;
    wos.suffixes = {QStringLiteral("ciw")};
    wos.note = QStringLiteral("Web of Science 导出的 ciw 题录");
    out << wos;

    ImportFilter ris;
    ris.id = QStringLiteral("ris");
    ris.name = QStringLiteral("RIS");
    ris.format = ReferenceImporter::Format::Ris;
    ris.suffixes = {QStringLiteral("ris")};
    ris.note = QStringLiteral("通用 RIS 题录");
    out << ris;

    ImportFilter cnki;
    cnki.id = QStringLiteral("cnki-enw");
    cnki.name = QStringLiteral("知网/万方 (EndNote)");
    cnki.format = ReferenceImporter::Format::Enw;
    cnki.suffixes = {QStringLiteral("enw"), QStringLiteral("txt")};
    cnki.note = QStringLiteral("中文数据库 EndNote 导出；GB18030 编码自动识别");
    cnki.fixedBookToJournal = true;
    out << cnki;

    return out;
}

} // namespace

ImportFilterRegistry::ImportFilterRegistry() { load(); }

ImportFilterRegistry& ImportFilterRegistry::instance() {
    static ImportFilterRegistry registry;
    return registry;
}

void ImportFilterRegistry::load() {
    m_filters = defaultFilters();
    QSettings settings;
    const QByteArray raw = settings.value(QStringLiteral("bibliography/filters")).toByteArray();
    if (raw.isEmpty()) return;
    const QJsonArray arr = QJsonDocument::fromJson(raw).array();
    for (const QJsonValue& v : arr) {
        const ImportFilter user = ImportFilter::fromJson(v.toObject());
        if (user.id.isEmpty()) continue;
        bool replaced = false;
        for (int i = 0; i < m_filters.size(); ++i) {
            if (m_filters.at(i).id == user.id) {
                // 用户改名：只覆盖 name，内置规则保持不变
                m_filters[i].name = user.name;
                replaced = true;
                break;
            }
        }
        if (!replaced) m_filters << user;
    }
}

void ImportFilterRegistry::save() const {
    QJsonArray arr;
    for (const ImportFilter& f : m_filters) arr.append(f.toJson());
    QSettings settings;
    settings.setValue(QStringLiteral("bibliography/filters"),
                      QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

ImportFilter ImportFilterRegistry::find(const QString& id) const {
    for (const ImportFilter& f : m_filters) {
        if (f.id == id) return f;
    }
    return {};
}

QStringList ImportFilterRegistry::ids() const {
    QStringList out;
    for (const ImportFilter& f : m_filters) out << f.id;
    return out;
}

bool ImportFilterRegistry::install(const ImportFilter& filter, QString* error) {
    if (filter.id.isEmpty()) {
        if (error) *error = QStringLiteral("过滤器 id 不能为空");
        return false;
    }
    for (int i = 0; i < m_filters.size(); ++i) {
        if (m_filters.at(i).id == filter.id) {
            if (m_filters.at(i).builtIn) {
                m_filters[i].name = filter.name;
            } else {
                m_filters[i] = filter;
            }
            save();
            return true;
        }
    }
    m_filters << filter;
    save();
    return true;
}

bool ImportFilterRegistry::rename(const QString& id, const QString& newName) {
    if (newName.trimmed().isEmpty()) return false;
    for (int i = 0; i < m_filters.size(); ++i) {
        if (m_filters.at(i).id == id) {
            m_filters[i].name = newName.trimmed();
            save();
            return true;
        }
    }
    return false;
}

void ImportFilterRegistry::resetToDefaults() {
    m_filters = defaultFilters();
    save();
}

ImportResult ImportFilterRegistry::import(const QString& path, const QString& filterId) {
    const ImportFilter filter = find(filterId);
    if (filter.id.isEmpty()) {
        ImportResult r;
        r.issues << QStringLiteral("未找到导入过滤器：") + filterId;
        return r;
    }
    ImportResult result = ReferenceImporter::fromFile(path, filter.format);
    applyPreprocessing(&result, filter);
    return result;
}

void ImportFilterRegistry::applyPreprocessing(ImportResult* result, const ImportFilter& filter) {
    if (!result) return;
    if (filter.fixedBookToJournal) {
        // EndNote Import 过滤器 bug：中文数据库把期刊名写入 %B（booktitle），
        // 这里把它们移到 journal，避免"论文标题和期刊名称混合"。
        for (BibEntry& entry : result->entries) {
            const QString book = entry.get(QStringLiteral("booktitle"));
            if (!book.isEmpty() && entry.get(QStringLiteral("journal")).isEmpty()) {
                entry.fields.insert(QStringLiteral("journal"), book);
                entry.fields.remove(QStringLiteral("booktitle"));
                entry.type = QStringLiteral("article");
            }
        }
    }
}

} // namespace PaperStudio::Bib
