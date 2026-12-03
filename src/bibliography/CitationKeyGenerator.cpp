#include "CitationKeyGenerator.h"

#include <QRegularExpression>
#include <QSet>

namespace PaperStudio::Bib {
namespace {

bool isCjk(QChar c) {
    const ushort v = c.unicode();
    return v >= 0x4e00 && v <= 0x9fff;
}

QString asciiOnly(const QString& input) {
    QString out;
    for (const QChar c : normalizeText(input)) {
        if (c.isLetterOrNumber()) out.append(c.toLower());
    }
    return out.isEmpty() ? QStringLiteral("anon") : out;
}

QString firstTitleWord(const BibEntry& e) {
    const QString t = normalizeText(e.title());
    if (t.isEmpty()) return QStringLiteral("untitled");
    for (const QChar c : t) if (isCjk(c)) {
        QString cjk;
        for (const QChar ch : t) if (isCjk(ch)) { cjk.append(ch); if (cjk.size() == 2) break; }
        return asciiOnly(cjk);
    }
    static const QRegularExpression wordRe(QStringLiteral("[a-z0-9]{3,}"));
    const QRegularExpressionMatch m = wordRe.match(t);
    return m.hasMatch() ? m.captured() : QStringLiteral("untitled");
}

} // namespace

CitationKeyGenerator::CitationKeyGenerator(QString templateText)
    : m_template(std::move(templateText)) {}

QString CitationKeyGenerator::chineseSurnamePinyin(const QString& surname) {
    static const QMap<QString, QString> table = {
        {QStringLiteral("张"), QStringLiteral("zhang")}, {QStringLiteral("王"), QStringLiteral("wang")},
        {QStringLiteral("李"), QStringLiteral("li")}, {QStringLiteral("赵"), QStringLiteral("zhao")},
        {QStringLiteral("刘"), QStringLiteral("liu")}, {QStringLiteral("陈"), QStringLiteral("chen")},
        {QStringLiteral("杨"), QStringLiteral("yang")}, {QStringLiteral("黄"), QStringLiteral("huang")},
        {QStringLiteral("周"), QStringLiteral("zhou")}, {QStringLiteral("吴"), QStringLiteral("wu")},
        {QStringLiteral("徐"), QStringLiteral("xu")}, {QStringLiteral("孙"), QStringLiteral("sun")},
        {QStringLiteral("胡"), QStringLiteral("hu")}, {QStringLiteral("朱"), QStringLiteral("zhu")},
        {QStringLiteral("高"), QStringLiteral("gao")}, {QStringLiteral("林"), QStringLiteral("lin")},
        {QStringLiteral("何"), QStringLiteral("he")}, {QStringLiteral("郭"), QStringLiteral("guo")},
        {QStringLiteral("马"), QStringLiteral("ma")}, {QStringLiteral("罗"), QStringLiteral("luo")},
        {QStringLiteral("梁"), QStringLiteral("liang")}, {QStringLiteral("宋"), QStringLiteral("song")},
        {QStringLiteral("郑"), QStringLiteral("zheng")}, {QStringLiteral("谢"), QStringLiteral("xie")},
        {QStringLiteral("韩"), QStringLiteral("han")}, {QStringLiteral("唐"), QStringLiteral("tang")},
        {QStringLiteral("冯"), QStringLiteral("feng")}, {QStringLiteral("于"), QStringLiteral("yu")},
        {QStringLiteral("董"), QStringLiteral("dong")}, {QStringLiteral("萧"), QStringLiteral("xiao")},
        {QStringLiteral("程"), QStringLiteral("cheng")}, {QStringLiteral("曹"), QStringLiteral("cao")},
        {QStringLiteral("袁"), QStringLiteral("yuan")}, {QStringLiteral("邓"), QStringLiteral("deng")},
        {QStringLiteral("许"), QStringLiteral("xu")}, {QStringLiteral("傅"), QStringLiteral("fu")},
        {QStringLiteral("沈"), QStringLiteral("shen")}, {QStringLiteral("曾"), QStringLiteral("zeng")},
        {QStringLiteral("彭"), QStringLiteral("peng")}, {QStringLiteral("吕"), QStringLiteral("lv")},
        {QStringLiteral("苏"), QStringLiteral("su")}, {QStringLiteral("卢"), QStringLiteral("lu")},
        {QStringLiteral("蒋"), QStringLiteral("jiang")}, {QStringLiteral("蔡"), QStringLiteral("cai")},
        {QStringLiteral("贾"), QStringLiteral("jia")}, {QStringLiteral("丁"), QStringLiteral("ding")},
        {QStringLiteral("魏"), QStringLiteral("wei")}, {QStringLiteral("薛"), QStringLiteral("xue")},
        {QStringLiteral("叶"), QStringLiteral("ye")}, {QStringLiteral("阎"), QStringLiteral("yan")},
        {QStringLiteral("余"), QStringLiteral("yu")}, {QStringLiteral("潘"), QStringLiteral("pan")},
        {QStringLiteral("杜"), QStringLiteral("du")}, {QStringLiteral("戴"), QStringLiteral("dai")},
        {QStringLiteral("夏"), QStringLiteral("xia")}, {QStringLiteral("钟"), QStringLiteral("zhong")},
        {QStringLiteral("汪"), QStringLiteral("wang")}, {QStringLiteral("田"), QStringLiteral("tian")},
        {QStringLiteral("任"), QStringLiteral("ren")}, {QStringLiteral("姜"), QStringLiteral("jiang")},
        {QStringLiteral("范"), QStringLiteral("fan")}, {QStringLiteral("方"), QStringLiteral("fang")},
        {QStringLiteral("石"), QStringLiteral("shi")}, {QStringLiteral("姚"), QStringLiteral("yao")},
        {QStringLiteral("谭"), QStringLiteral("tan")}, {QStringLiteral("廖"), QStringLiteral("liao")},
        {QStringLiteral("邹"), QStringLiteral("zou")}, {QStringLiteral("熊"), QStringLiteral("xiong")},
        {QStringLiteral("金"), QStringLiteral("jin")}, {QStringLiteral("陆"), QStringLiteral("lu")},
        {QStringLiteral("郝"), QStringLiteral("hao")}, {QStringLiteral("孔"), QStringLiteral("kong")},
        {QStringLiteral("白"), QStringLiteral("bai")}, {QStringLiteral("崔"), QStringLiteral("cui")},
        {QStringLiteral("康"), QStringLiteral("kang")}, {QStringLiteral("毛"), QStringLiteral("mao")},
        {QStringLiteral("秦"), QStringLiteral("qin")}, {QStringLiteral("江"), QStringLiteral("jiang")},
        {QStringLiteral("史"), QStringLiteral("shi")}, {QStringLiteral("顾"), QStringLiteral("gu")},
        {QStringLiteral("侯"), QStringLiteral("hou")}, {QStringLiteral("邵"), QStringLiteral("shao")},
        {QStringLiteral("孟"), QStringLiteral("meng")}, {QStringLiteral("龙"), QStringLiteral("long")},
        {QStringLiteral("万"), QStringLiteral("wan")}, {QStringLiteral("段"), QStringLiteral("duan")},
        {QStringLiteral("雷"), QStringLiteral("lei")}, {QStringLiteral("钱"), QStringLiteral("qian")},
        {QStringLiteral("汤"), QStringLiteral("tang")}, {QStringLiteral("尹"), QStringLiteral("yin")},
        {QStringLiteral("黎"), QStringLiteral("li")}, {QStringLiteral("易"), QStringLiteral("yi")},
        {QStringLiteral("常"), QStringLiteral("chang")}, {QStringLiteral("武"), QStringLiteral("wu")},
        {QStringLiteral("乔"), QStringLiteral("qiao")}, {QStringLiteral("贺"), QStringLiteral("he")},
        {QStringLiteral("赖"), QStringLiteral("lai")}, {QStringLiteral("龚"), QStringLiteral("gong")},
        {QStringLiteral("文"), QStringLiteral("wen")}, {QStringLiteral("庞"), QStringLiteral("pang")},
        {QStringLiteral("欧阳"), QStringLiteral("ouyang")}, {QStringLiteral("上官"), QStringLiteral("shangguan")},
        {QStringLiteral("司马"), QStringLiteral("sima")}, {QStringLiteral("诸葛"), QStringLiteral("zhuge")},
        {QStringLiteral("东方"), QStringLiteral("dongfang")}, {QStringLiteral("慕容"), QStringLiteral("murong")},
    };
    return table.value(surname, QStringLiteral("anon"));
}

QString CitationKeyGenerator::render(const BibEntry& entry) const {
    const QStringList authors = entry.authors();
    QString surname = QStringLiteral("anon");
    if (!authors.isEmpty()) {
        QString first = authors.first();
        if (first.contains(QChar(','))) first = first.section(QChar(','), 0, 0).trimmed();
        bool hasCjk = false;
        for (const QChar c : first) if (isCjk(c)) { hasCjk = true; break; }
        if (hasCjk) {
            QString cjk;
            for (const QChar c : first) if (isCjk(c)) cjk.append(c);
            const QString compound = cjk.left(2);
            const QString surnameChars = (compound == QStringLiteral("欧阳") || compound == QStringLiteral("上官")
                || compound == QStringLiteral("司马") || compound == QStringLiteral("诸葛")
                || compound == QStringLiteral("东方") || compound == QStringLiteral("慕容")) ? compound : cjk.left(1);
            surname = chineseSurnamePinyin(surnameChars);
        } else {
            static const QRegularExpression wordRe(QStringLiteral("[A-Za-z]+"));
            QRegularExpressionMatchIterator it = wordRe.globalMatch(first);
            QString last;
            while (it.hasNext()) last = it.next().captured();
            surname = last.isEmpty() ? asciiOnly(first) : last.toLower();
        }
    }
    QString year = entry.year();
    year.remove(QRegularExpression(QStringLiteral("\\D")));
    if (year.size() > 4) year = year.left(4);
    if (year.isEmpty()) year = QStringLiteral("nodate");

    static const QRegularExpression placeholder(QStringLiteral("\\$\\{([^}]+)\\}"));
    QString out;
    int last = 0;
    QRegularExpressionMatchIterator it = placeholder.globalMatch(m_template);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += m_template.mid(last, m.capturedStart() - last);
        const QString token = m.captured(1).trimmed();
        if (token == QStringLiteral("author") || token == QStringLiteral("author:lower")
            || token == QStringLiteral("author:pinyin")) out += surname;
        else if (token == QStringLiteral("year")) out += year;
        else if (token == QStringLiteral("title:first")) out += firstTitleWord(entry);
        else if (token == QStringLiteral("type")) out += entry.type;
        last = m.capturedEnd();
    }
    out += m_template.mid(last);
    out.remove(QRegularExpression(QStringLiteral("\\s")));
    out.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")));
    return out.isEmpty() ? QStringLiteral("ref") : out;
}

bool CitationKeyGenerator::isBbtStableKey(const QString& key) {
    static const QRegularExpression re(QStringLiteral("^[A-Z][A-Za-z]+\\d{4}[A-Za-z]+$"));
    return re.match(key).hasMatch();
}

QString CitationKeyGenerator::makeUnique(const QString& base, const QList<QString>& used) {
    const QSet<QString> taken = QSet<QString>(used.begin(), used.end());
    if (!taken.contains(base)) return base;
    for (char c = 'a'; c <= 'z'; ++c) {
        const QString cand = base + QChar(c);
        if (!taken.contains(cand)) return cand;
    }
    int i = 2;
    while (taken.contains(base + QString::number(i))) ++i;
    return base + QString::number(i);
}

QMap<QString, QString> CitationKeyGenerator::regenerate(const QList<BibEntry>& entries,
                                                         bool preserveExisting) const {
    QMap<QString, QString> mapping;
    QList<QString> used;
    for (const BibEntry& e : entries) {
        QString newKey;
        if (preserveExisting && (isBbtStableKey(e.key) || !e.get(QStringLiteral("citationkey")).isEmpty())) {
            newKey = e.get(QStringLiteral("citationkey"));
            if (newKey.isEmpty()) newKey = e.key;
        } else {
            newKey = makeUnique(render(e), used);
        }
        mapping.insert(e.key, newKey);
        used << newKey;
    }
    return mapping;
}

} // namespace PaperStudio::Bib
