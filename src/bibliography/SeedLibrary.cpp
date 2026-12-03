#include "SeedLibrary.h"

namespace PaperStudio {
namespace Bib {

QList<BibEntry> SeedLibrary::entries() {
    BibEntry cn;
    cn.type = QStringLiteral("article");
    cn.key = QStringLiteral("zhang2023");
    cn.source = QStringLiteral("seed");
    cn.fields.insert(QStringLiteral("title"), QStringLiteral("深度学习驱动的自然语言处理综述"));
    cn.fields.insert(QStringLiteral("author"), QStringLiteral("张三 and 李四"));
    cn.fields.insert(QStringLiteral("year"), QStringLiteral("2023"));
    cn.fields.insert(QStringLiteral("journal"), QStringLiteral("计算机学报"));

    BibEntry en;
    en.type = QStringLiteral("article");
    en.key = QStringLiteral("nature2020");
    en.source = QStringLiteral("seed");
    en.fields.insert(QStringLiteral("title"), QStringLiteral("Deep learning and the future of science"));
    en.fields.insert(QStringLiteral("author"), QStringLiteral("Smith, John and Doe, Jane"));
    en.fields.insert(QStringLiteral("year"), QStringLiteral("2020"));
    en.fields.insert(QStringLiteral("journal"), QStringLiteral("Nature"));

    return {cn, en};
}

} // namespace Bib
} // namespace PaperStudio
