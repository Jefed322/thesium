#include "TemplateLibrary.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QUuid>

namespace paper {
namespace convert {

namespace {

struct CatalogSpec {
    QString id;
    QString name;
    QString org;
    QString category;
    QString description;
    QString sourceUrl;
    QString preview;
    QString license;
    QString kind;
    QString language;
};

QVector<CatalogSpec> loadCatalog() {
    QVector<CatalogSpec> result;
    QFile file(QStringLiteral(":/templates/catalog.json"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return result;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return result;
    const QJsonArray entries = doc.object().value(QStringLiteral("entries")).toArray();
    for (const QJsonValue& value : entries) {
        const QJsonObject obj = value.toObject();
        CatalogSpec spec;
        spec.id = obj.value(QStringLiteral("id")).toString();
        spec.name = obj.value(QStringLiteral("name")).toString();
        spec.org = obj.value(QStringLiteral("org")).toString();
        spec.category = obj.value(QStringLiteral("category")).toString();
        spec.description = obj.value(QStringLiteral("description")).toString();
        spec.sourceUrl = obj.value(QStringLiteral("source")).toString();
        spec.preview = obj.value(QStringLiteral("preview")).toString();
        spec.license = obj.value(QStringLiteral("license")).toString();
        spec.kind = obj.value(QStringLiteral("kind")).toString();
        spec.language = obj.value(QStringLiteral("language")).toString();
        if (!spec.id.isEmpty() && !spec.name.isEmpty()) result.append(spec);
    }
    return result;
}

QString fill(QString text, const CatalogSpec& spec) {
    text.replace(QStringLiteral("@NAME@"), spec.name);
    text.replace(QStringLiteral("@ORG@"), spec.org);
    return text;
}

QString catalogHeader(const CatalogSpec& spec) {
    QString header = QStringLiteral(
        "% name: %1\n"
        "% category: %2\n"
        "% description: %3\n"
        "% source: %4\n"
        "% 说明: 这是 Thesium 内置起始稿，并非官方排版文件；正式提交请使用来源仓库中的官方模板。\n")
        .arg(spec.name, spec.category, spec.description, spec.sourceUrl);
    return header;
}

QString thesisStarter(const CatalogSpec& spec) {
    const QString body = QStringLiteral(R"TEX(
\documentclass[UTF8,a4paper,12pt]{ctexrep}
\usepackage{amsmath,amssymb}
\usepackage{graphicx}
\usepackage{booktabs}
\usepackage{longtable}
\usepackage[numbers]{natbib}
\usepackage{geometry}
\geometry{top=25mm,bottom=25mm,left=30mm,right=25mm}
\usepackage[hidelinks]{hyperref}
\setlength{\parindent}{2em}
\setlength{\parskip}{0.35em}
\title{@ORG@学位论文起始稿}
\author{作者姓名}
\date{2026年11月}
\begin{document}
\begin{titlepage}
\centering
{\zihao{2}\bfseries @ORG@}\par
\vspace{8mm}
{\zihao{1}\bfseries 学位论文题目}\par
\vspace{4mm}
{\zihao{3} —— 副标题（可选）}\par
\vfill
\begin{tabular}{rl}
学位类别 & 学术学位 \\[2mm]
学科专业 & 水产养殖 \\[2mm]
研究方向 & 鱼类遗传育种 \\[2mm]
作者姓名 & 作者姓名 \\[2mm]
指导教师 & 导师姓名 \\[2mm]
完成日期 & 2026年11月 \\
\end{tabular}
\vfill
{\zihao{4} @ORG@}\par
\vspace{4mm}
{\zihao{4} 2026年11月}\par
\end{titlepage}

\tableofcontents
\chapter{绪论}
\section{研究背景与意义}
在这里概述研究背景、产业或学科需求，以及本研究的理论意义和应用价值。
\section{国内外研究进展}
梳理国内外相关研究，指出尚待解决的关键问题。
\section{本文研究内容}
说明本文的研究目标、技术路线和章节安排。

\chapter{材料与方法}
\section{实验材料}
列出实验对象、样本来源、主要试剂与仪器设备。
\section{实验方法}
按可复现的方式描述实验设计、数据采集和统计分析方法。
\section{数据分析}
说明数据预处理、模型选择和显著性检验方法。

\chapter{结果与分析}
\section{主要结果}
以图表和文字结合的方式呈现核心结果。示例表格如下：
\begin{table}[htbp]
\centering
\caption{示例数据表}
\begin{tabular}{lccc}
\toprule
处理组 & 样本数 & 均值 & 标准差 \\
\midrule
对照组 & 30 & 12.4 & 1.8 \\
处理组 A & 30 & 15.2 & 2.1 \\
处理组 B & 30 & 14.1 & 1.9 \\
\bottomrule
\end{tabular}
\end{table}
\section{结果讨论}
解释结果的形成机制，并与已有研究进行比较。

\chapter{讨论与结论}
\section{综合讨论}
归纳主要发现，说明创新点和局限性。
\section{结论与展望}
总结研究结论，提出后续研究方向。

\begin{thebibliography}{9}
\bibitem{ref1} 作者. 题名[J]. 期刊名, 2025, 45(3): 1--10.
\bibitem{ref2} 作者. 书名[M]. 出版地: 出版社, 2024.
\end{thebibliography}
\end{document}
)TEX");
    return catalogHeader(spec) + fill(body, spec);
}

QString proposalStarter(const CatalogSpec& spec) {
    const QString body = QStringLiteral(R"TEX(
\documentclass[UTF8,a4paper,12pt]{ctexart}
\usepackage{amsmath,amssymb}
\usepackage{graphicx}
\usepackage{booktabs}
\usepackage{geometry}
\geometry{top=25mm,bottom=25mm,left=28mm,right=25mm}
\usepackage[hidelinks]{hyperref}
\setlength{\parindent}{2em}
\title{@ORG@开题报告}
\author{作者姓名}
\date{2026年11月}
\begin{document}
\maketitle
\section{选题背景与研究意义}
说明研究问题的来源、学科或产业需求，以及研究的理论意义和应用价值。
\section{国内外研究现状}
综述国内外相关研究进展，提炼已有工作的不足和尚未解决的关键问题。
\section{研究目标与研究内容}
\subsection{研究目标}
用一段话概括本研究要解决的核心问题和预期达到的目标。
\subsection{研究内容}
\begin{enumerate}
\item 研究内容一：明确对象、变量和预期产出。
\item 研究内容二：说明技术路线和关键实验。
\item 研究内容三：说明数据分析和验证方式。
\end{enumerate}
\section{研究方案与技术路线}
描述实验设计、样本规模、数据采集、统计分析和质量控制方案。
\section{进度安排}
\begin{table}[htbp]
\centering
\begin{tabular}{ll}
\toprule
时间 & 工作内容 \\
\midrule
2026年12月--2027年3月 & 文献调研与方案细化 \\
2027年4月--2027年9月 & 实验实施与数据采集 \\
2027年10月--2028年3月 & 数据分析与论文撰写 \\
\bottomrule
\end{tabular}
\end{table}
\section{预期成果}
列出预期论文、专利、技术报告或示范应用。
\section{参考文献}
\begin{thebibliography}{9}
\bibitem{ref1} 作者. 题名[J]. 期刊名, 2025, 45(3): 1--10.
\bibitem{ref2} 作者. 书名[M]. 出版地: 出版社, 2024.
\end{thebibliography}
\end{document}
)TEX");
    return catalogHeader(spec) + fill(body, spec);
}

QString reportStarter(const CatalogSpec& spec) {
    const QString body = QStringLiteral(R"TEX(
\documentclass[UTF8,a4paper,12pt]{ctexart}
\usepackage{amsmath,amssymb}
\usepackage{graphicx}
\usepackage{booktabs}
\usepackage{geometry}
\geometry{top=25mm,bottom=25mm,left=28mm,right=25mm}
\usepackage[hidelinks]{hyperref}
\setlength{\parindent}{2em}
\title{@ORG@报告}
\author{作者姓名}
\date{2026年11月}
\begin{document}
\maketitle
\begin{abstract}
用一段话概括报告的目的、方法、主要结果和结论。
\end{abstract}
\section{背景与目标}
说明任务来源、应用场景和报告需要回答的问题。
\section{材料与方法}
描述数据来源、实验或调查方法、分析工具和质量控制措施。
\section{结果与分析}
结合图表呈现主要结果，并解释结果的含义。
\section{结论与建议}
总结主要结论，提出可执行的改进建议。
\section{参考文献}
\begin{thebibliography}{9}
\bibitem{ref1} 作者. 题名[R]. 出版地: 机构, 2025.
\end{thebibliography}
\end{document}
)TEX");
    return catalogHeader(spec) + fill(body, spec);
}

QString cvCommonPreamble() {
    return QStringLiteral(R"TEX(
\documentclass[UTF8,a4paper,10pt]{ctexart}
\usepackage[margin=16mm]{geometry}
\usepackage{xcolor}
\usepackage{enumitem}
\usepackage{titlesec}
\usepackage[hidelinks]{hyperref}
\definecolor{accent}{HTML}{1F4E79}
\definecolor{muted}{HTML}{64748B}
\pagestyle{empty}
\setlength{\parindent}{0pt}
\setlength{\parskip}{0.25em}
\titleformat{\section}{\large\bfseries\color{accent}}{}{0em}{}[\vspace{-3pt}{\color{accent}\rule{\linewidth}{0.6pt}}]
\titlespacing*{\section}{0pt}{10pt}{6pt}
\begin{document}
)TEX");
}

QString cvTokens(QString body, const CatalogSpec& spec) {
    const bool en = spec.language == QStringLiteral("en");
    body.replace(QStringLiteral("@PERSON@"), en ? QStringLiteral("Your Name") : QStringLiteral("姓名"));
    body.replace(QStringLiteral("@CONTACT@"), en ? QStringLiteral("Phone  |  Email  |  City")
                                                  : QStringLiteral("手机 ｜ 邮箱 ｜ 城市"));
    body.replace(QStringLiteral("@SEC_PROFILE@"), en ? QStringLiteral("Profile") : QStringLiteral("个人简介"));
    body.replace(QStringLiteral("@SEC_EDU@"), en ? QStringLiteral("Education") : QStringLiteral("教育背景"));
    body.replace(QStringLiteral("@SEC_WORK@"), en ? QStringLiteral("Experience") : QStringLiteral("工作与研究经历"));
    body.replace(QStringLiteral("@SEC_SKILLS@"), en ? QStringLiteral("Skills") : QStringLiteral("专业技能"));
    body.replace(QStringLiteral("@SEC_AWARDS@"), en ? QStringLiteral("Honors") : QStringLiteral("荣誉与奖励"));
    body.replace(QStringLiteral("@SEC_PUBLICATIONS@"), en ? QStringLiteral("Selected Publications") : QStringLiteral("代表论文"));
    body.replace(QStringLiteral("@PROFILE_TEXT@"), en
        ? QStringLiteral("Graduate researcher in aquaculture genetics and aquatic ecology, focused on reproducible data analysis and clear scientific writing.")
        : QStringLiteral("水产养殖与水生生态方向研究生，关注鱼类遗传育种、生态监测与可复现的数据分析。"));
    body.replace(QStringLiteral("@DEGREE@"), en ? QStringLiteral("M.S. in Aquaculture") : QStringLiteral("理学硕士 · 水产养殖"));
    body.replace(QStringLiteral("@SCHOOL@"), en ? QStringLiteral("Example University · 2022--2025") : QStringLiteral("示例大学 · 2022--2025"));
    body.replace(QStringLiteral("@JOB@"), en ? QStringLiteral("Research Assistant · Example Institute · 2024--Present")
                                             : QStringLiteral("研究助理 · 示例研究所 · 2024--至今"));
    body.replace(QStringLiteral("@PROJECT@"), en
        ? QStringLiteral("Fish genetics and aquatic ecology monitoring; field sampling, statistical modelling and technical reporting.")
        : QStringLiteral("鱼类遗传育种与生态监测项目；负责野外采样、统计建模与技术报告撰写。"));
    body.replace(QStringLiteral("@SKILL1@"), en ? QStringLiteral("LaTeX, R, Python, reproducible reporting")
                                                 : QStringLiteral("LaTeX 排版、R / Python 数据分析、可复现报告"));
    body.replace(QStringLiteral("@SKILL2@"), en ? QStringLiteral("Reference management, experimental design, academic writing")
                                                 : QStringLiteral("文献管理、实验设计、学术写作与项目汇报"));
    body.replace(QStringLiteral("@AWARD@"), en ? QStringLiteral("Outstanding Graduate Student · University Fellowship")
                                               : QStringLiteral("优秀研究生 · 校级奖学金"));
    body.replace(QStringLiteral("@PUB1@"), en
        ? QStringLiteral("Your Name, et al. A reproducible workflow for fish growth analysis. 2025.")
        : QStringLiteral("姓名, 等. 鱼类生长性状的可复现分析流程. 2025."));
    body.replace(QStringLiteral("@PUB2@"), en
        ? QStringLiteral("Your Name, et al. Community structure of plankton in a subtropical lake. 2024.")
        : QStringLiteral("姓名, 等. 亚热带湖泊浮游生物群落结构. 2024."));
    return body;
}

QString cvModernBody() {
    return QStringLiteral(R"TEX(
{\zihao{2}\bfseries @PERSON@}\hfill{\small\color{muted}@CONTACT@}\par
\vspace{2pt}{\color{accent}\rule{\linewidth}{1.2pt}}
\section{@SEC_PROFILE@}
@PROFILE_TEXT@
\section{@SEC_EDU@}
\begin{tabular}{@{}p{0.22\textwidth}p{0.68\textwidth}@{}}
\textbf{@DEGREE@} & @SCHOOL@ \\
\end{tabular}
\section{@SEC_WORK@}
\textbf{@JOB@}\par
@PROJECT@
\section{@SEC_SKILLS@}
\begin{itemize}[leftmargin=1.2em,itemsep=2pt]
\item @SKILL1@
\item @SKILL2@
\end{itemize}
\section{@SEC_AWARDS@}
@AWARD@
)TEX");
}

QString cvClassicBody() {
    return QStringLiteral(R"TEX(
\begin{center}
{\zihao{2}\bfseries @PERSON@}\\[2pt]
{\small\color{muted}@CONTACT@}
\end{center}
\vspace{-2pt}{\color{accent}\rule{\linewidth}{0.6pt}}
\section{@SEC_PROFILE@}
@PROFILE_TEXT@
\section{@SEC_EDU@}
\textbf{@DEGREE@}\hfill @SCHOOL@
\section{@SEC_WORK@}
\textbf{@JOB@}\par
@PROJECT@
\section{@SEC_SKILLS@}
\begin{itemize}[leftmargin=1.2em,itemsep=2pt]
\item @SKILL1@
\item @SKILL2@
\end{itemize}
\section{@SEC_AWARDS@}
@AWARD@
)TEX");
}

QString cvSidebarBody() {
    return QStringLiteral(R"TEX(
\begin{minipage}[t]{0.30\textwidth}
\vspace{0pt}
{\zihao{3}\bfseries\color{accent}@PERSON@}\par
\vspace{2pt}{\small\color{muted}@CONTACT@}\par
\section*{@SEC_SKILLS@}
\small
\begin{itemize}[leftmargin=1em,itemsep=2pt]
\item @SKILL1@
\item @SKILL2@
\end{itemize}
\section*{@SEC_AWARDS@}
\small @AWARD@
\end{minipage}\hfill
\begin{minipage}[t]{0.64\textwidth}
\vspace{0pt}
\section{@SEC_PROFILE@}
@PROFILE_TEXT@
\section{@SEC_EDU@}
\textbf{@DEGREE@}\par
@SCHOOL@
\section{@SEC_WORK@}
\textbf{@JOB@}\par
@PROJECT@
\section{@SEC_PUBLICATIONS@}
\begin{enumerate}[leftmargin=1.2em,itemsep=2pt]
\item @PUB1@
\item @PUB2@
\end{enumerate}
\end{minipage}
)TEX");
}

QString cvDataBody() {
    return QStringLiteral(R"TEX(
{\zihao{2}\bfseries @PERSON@}\hfill{\small\color{muted}@CONTACT@}\par
\vspace{2pt}{\color{accent}\rule{\linewidth}{1.2pt}}
\section{@SEC_PROFILE@}
@PROFILE_TEXT@
\section{@SEC_EDU@}
\textbf{@DEGREE@}\hfill @SCHOOL@
\section{@SEC_WORK@}
\textbf{@JOB@}\par
@PROJECT@
\section{@SEC_SKILLS@}
\begin{tabular}{@{}p{0.22\textwidth}p{0.68\textwidth}@{}}
\textbf{Data} & SQL, Python (pandas), R, reproducible pipelines \\
\textbf{Writing} & LaTeX, technical reports, data visualization \\
\textbf{Domain} & Aquaculture genetics, aquatic ecology monitoring \\
\end{tabular}
\section{@SEC_AWARDS@}
@AWARD@
)TEX");
}

QString cvStarter(const CatalogSpec& spec) {
    QString body;
    if (spec.kind == QStringLiteral("cv-classic")) {
        body = cvClassicBody();
    } else if (spec.kind == QStringLiteral("cv-sidebar")) {
        body = cvSidebarBody();
    } else if (spec.kind == QStringLiteral("cv-data")) {
        body = cvDataBody();
    } else if (spec.kind == QStringLiteral("cv-compact")) {
        body = cvModernBody();
        body.prepend(QStringLiteral("\\fontsize{9.5}{12}\\selectfont\n"));
    } else {
        body = cvModernBody();
    }
    return catalogHeader(spec) + cvCommonPreamble() + cvTokens(body, spec)
        + QStringLiteral("\n\\end{document}\n");
}

QString starterFor(const CatalogSpec& spec) {
    if (spec.kind == QStringLiteral("proposal")) return proposalStarter(spec);
    if (spec.kind == QStringLiteral("report")) return reportStarter(spec);
    if (spec.kind.startsWith(QStringLiteral("cv-"))) return cvStarter(spec);
    return thesisStarter(spec);
}

} // namespace

TemplateLibrary::TemplateLibrary(QString userDir)
    : m_userDir(std::move(userDir)) {
    if (m_userDir.isEmpty()) m_userDir = defaultUserDir();
    QDir().mkpath(m_userDir);
    m_templates = builtinTemplates();
    loadUserTemplates();
}

QString TemplateLibrary::defaultUserDir() {
    return QDir(QStandardPaths::writableLocation(
                    QStandardPaths::AppLocalDataLocation))
        .absoluteFilePath(QStringLiteral("templates"));
}

QVector<TemplateRecord> TemplateLibrary::builtinTemplates() {
    QVector<TemplateRecord> result;

    TemplateRecord thesis;
    thesis.id = QStringLiteral("builtin-thesis-cn");
    thesis.name = QStringLiteral("中文学位论文");
    thesis.category = QStringLiteral("学位论文");
    thesis.description = QStringLiteral("ctexart + GB/T 7714 基础导言区");
    thesis.builtin = true;
    thesis.content = QStringLiteral(R"PAPER(% PAPERSTUDIO_TEMPLATE
\documentclass[UTF8,a4paper,openany]{ctexart}
\usepackage{amsmath,amssymb}
\usepackage{graphicx}
\usepackage{booktabs}
\usepackage[numbers]{natbib}
\usepackage[top=25mm,bottom=25mm,left=30mm,right=25mm]{geometry}
\bibliographystyle{GBT7714-2005}
\begin{document}
\tableofcontents
\section{绪论}

\section{文献综述}

\section{研究方法}

\section{结论}

\bibliography{references}
\end{document}
)PAPER");
    result.append(thesis);

    TemplateRecord journal;
    journal.id = QStringLiteral("builtin-journal-en");
    journal.name = QStringLiteral("英文期刊论文");
    journal.category = QStringLiteral("期刊");
    journal.description = QStringLiteral("双栏 article + APA 引用基础导言区");
    journal.builtin = true;
    journal.content = QStringLiteral(R"PAPER(% PAPERSTUDIO_TEMPLATE
\documentclass[twocolumn,a4paper]{article}
\usepackage{amsmath,amssymb}
\usepackage{graphicx}
\usepackage{booktabs}
\usepackage[numbers]{natbib}
\usepackage[top=20mm,bottom=20mm,left=18mm,right=18mm]{geometry}
\bibliographystyle{apacite}
\begin{document}
\section{Introduction}

\section{Method}

\section{Results}

\section{Conclusion}

\bibliography{references}
\end{document}
)PAPER");
    result.append(journal);

    TemplateRecord report;
    report.id = QStringLiteral("builtin-tech-report");
    report.name = QStringLiteral("技术报告");
    report.category = QStringLiteral("报告");
    report.description = QStringLiteral("单栏报告，适合项目交付与实验记录");
    report.builtin = true;
    report.content = QStringLiteral(R"PAPER(% PAPERSTUDIO_TEMPLATE
\documentclass[UTF8,a4paper]{ctexart}
\usepackage{amsmath,amssymb}
\usepackage{graphicx}
\usepackage{booktabs}
\usepackage{listings}
\usepackage[top=22mm,bottom=22mm,left=25mm,right=25mm]{geometry}
\begin{document}
\section{背景与目标}

\section{方案设计}

\section{实验结果}

\section{风险与后续}
\end{document}
)PAPER");
    result.append(report);

    for (const CatalogSpec& spec : loadCatalog()) {
        TemplateRecord record;
        record.id = spec.id;
        record.name = spec.name;
        record.category = spec.category;
        record.description = spec.description;
        record.org = spec.org;
        record.sourceUrl = spec.sourceUrl;
        record.previewPath = spec.preview.isEmpty()
            ? QString() : QStringLiteral(":/") + spec.preview;
        record.license = spec.license;
        record.kind = spec.kind;
        record.language = spec.language;
        record.content = starterFor(spec);
        record.builtin = true;
        result.append(record);
    }

    return result;
}

void TemplateLibrary::loadUserTemplates() {
    const QDir dir(m_userDir);
    const QStringList files = dir.entryList({ QStringLiteral("*.tex") },
                                            QDir::Files, QDir::Name);
    for (const QString& fileName : files) {
        const QString path = dir.absoluteFilePath(fileName);
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
        const QString content = QString::fromUtf8(file.readAll());
        file.close();

        TemplateRecord record;
        record.id = QStringLiteral("user:") + fileName;
        record.path = path;
        record.category = QStringLiteral("用户模板");
        record.name = QFileInfo(fileName).completeBaseName();
        for (const QString& line : content.split('\n')) {
            const QString trimmed = line.trimmed();
            if (trimmed.startsWith(QStringLiteral("% name:"))) {
                record.name = trimmed.mid(7).trimmed();
            } else if (trimmed.startsWith(QStringLiteral("% category:"))) {
                record.category = trimmed.mid(11).trimmed();
            } else if (trimmed.startsWith(QStringLiteral("% description:"))) {
                record.description = trimmed.mid(14).trimmed();
            }
        }
        record.content = content;
        m_templates.append(record);
    }
}

QVector<TemplateRecord> TemplateLibrary::templates() const {
    return m_templates;
}

TemplateRecord TemplateLibrary::find(const QString& id) const {
    for (const TemplateRecord& record : m_templates) {
        if (record.id == id) return record;
    }
    return TemplateRecord();
}

bool TemplateLibrary::addUserTemplate(const QString& name, const QString& content,
                                      QString* error) {
    if (name.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("模板名称不能为空");
        return false;
    }
    const QString fileName = name.trimmed()
        .replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")),
                 QStringLiteral("_"))
        + QStringLiteral("-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)
        + QStringLiteral(".tex");
    const QString path = QDir(m_userDir).absoluteFilePath(fileName);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = file.errorString();
        return false;
    }
    QString header = QStringLiteral("% name: %1\n% category: 用户模板\n% description: 用户自定义模板\n")
        .arg(name.trimmed());
    file.write(header.toUtf8());
    file.write(content.toUtf8());
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    m_templates = builtinTemplates();
    loadUserTemplates();
    return true;
}

bool TemplateLibrary::removeUserTemplate(const QString& id, QString* error) {
    if (!id.startsWith(QStringLiteral("user:"))) {
        if (error) *error = QStringLiteral("内置模板不能删除");
        return false;
    }
    const QString fileName = id.mid(5);
    const QString path = QDir(m_userDir).absoluteFilePath(fileName);
    if (!QFile::remove(path)) {
        if (error) *error = QStringLiteral("无法删除模板文件");
        return false;
    }
    m_templates = builtinTemplates();
    loadUserTemplates();
    return true;
}

QString TemplateLibrary::apply(const QString& current,
                               const TemplateRecord& templateRecord) {
    if (templateRecord.content.isEmpty()) return current;

    const QString begin = QStringLiteral("\\begin{document}");
    const QString end = QStringLiteral("\\end{document}");
    const int currentBegin = current.indexOf(begin);
    const int currentEnd = current.indexOf(end);
    if (currentBegin < 0 || currentEnd < currentBegin) {
        return templateRecord.content;
    }

    const int bodyStart = currentBegin + begin.size();
    const QString body = current.mid(bodyStart, currentEnd - bodyStart);

    const int templateBegin = templateRecord.content.indexOf(begin);
    const int templateEnd = templateRecord.content.indexOf(end);
    if (templateBegin < 0 || templateEnd < templateBegin) {
        return templateRecord.content;
    }
    const int preambleEnd = templateBegin + begin.size();
    return templateRecord.content.left(preambleEnd)
        + body
        + end + QStringLiteral("\n");
}

QString TemplateLibrary::instantiate(const TemplateRecord& templateRecord) {
    return templateRecord.content;
}

namespace {

struct HeadingBlock {
    QString command;
    QString title;
    int start = 0;      // 命令起点
    int bodyStart = 0;  // 标题右花括号之后
    int end = 0;        // 下一个标题之前（含）
};

QVector<HeadingBlock> parseHeadings(const QString& text) {
    QVector<HeadingBlock> blocks;
    QRegularExpression re(
        QStringLiteral("\\\\(chapter|section|subsection|subsubsection|paragraph)\\*?"
                       "\\{((?:[^{}]|\\{[^{}]*\\})*)\\}"));
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        HeadingBlock b;
        b.command = m.captured(1);
        b.title = m.captured(2);
        b.start = m.capturedStart();
        b.bodyStart = m.capturedEnd();
        blocks.append(b);
    }
    for (int i = 0; i < blocks.size(); ++i) {
        blocks[i].end = (i + 1 < blocks.size()) ? blocks[i + 1].start : text.size();
    }
    return blocks;
}

QString normalizeHeading(QString title) {
    title.remove(QRegularExpression(
        QStringLiteral("\\\\[A-Za-z]+\\*?\\{((?:[^{}]|\\{[^{}]*\\})*)\\}")));
    title.replace(QStringLiteral("&"), QString());
    title.remove(QRegularExpression(
        QStringLiteral("[\\s\\\\{}~,.:;，。、：；（）()【】\\[\\]《》\"'“”‘’—\\-]+")));
    return title.toLower();
}

const QVector<QStringList>& headingAliases() {
    static const QVector<QStringList> groups = {
        {QStringLiteral("绪论"), QStringLiteral("引言"), QStringLiteral("研究背景"),
         QStringLiteral("研究背景与意义"), QStringLiteral("背景与目标"),
         QStringLiteral("introduction"), QStringLiteral("background")},
        {QStringLiteral("文献综述"), QStringLiteral("国内外研究进展"),
         QStringLiteral("国内外研究现状"), QStringLiteral("相关研究"),
         QStringLiteral("literaturereview"), QStringLiteral("relatedwork")},
        {QStringLiteral("研究方法"), QStringLiteral("材料与方法"), QStringLiteral("方法"),
         QStringLiteral("研究方案与技术路线"), QStringLiteral("method"),
         QStringLiteral("methods")},
        {QStringLiteral("结果与分析"), QStringLiteral("主要结果"), QStringLiteral("结果"),
         QStringLiteral("results")},
        {QStringLiteral("讨论"), QStringLiteral("综合讨论"), QStringLiteral("discussion")},
        {QStringLiteral("结论"), QStringLiteral("结论与展望"), QStringLiteral("结论与建议"),
         QStringLiteral("conclusion")},
        {QStringLiteral("参考文献"), QStringLiteral("reference"), QStringLiteral("references")},
        {QStringLiteral("摘要"), QStringLiteral("abstract")},
        {QStringLiteral("致谢"), QStringLiteral("acknowledgement"),
         QStringLiteral("acknowledgements")}
    };
    return groups;
}

bool headingsMatch(const QString& a, const QString& b) {
    const QString na = normalizeHeading(a);
    const QString nb = normalizeHeading(b);
    if (na.isEmpty() || nb.isEmpty()) return false;
    if (na == nb) return true;
    for (const QStringList& group : headingAliases()) {
        bool inA = false, inB = false;
        for (const QString& alias : group) {
            const QString n = normalizeHeading(alias);
            if (!inA && (na == n || (n.size() >= 3 && na.contains(n)))) inA = true;
            if (!inB && (nb == n || (n.size() >= 3 && nb.contains(n)))) inB = true;
        }
        if (inA && inB) return true;
    }
    return false;
}

QString trimmedBlock(const QString& text, int from, int to) {
    return text.mid(from, to - from).trimmed();
}

} // namespace

QString TemplateLibrary::instantiateWithContent(const QString& current,
                                                const TemplateRecord& templateRecord,
                                                QString* summary) {
    const QString fallback = instantiate(templateRecord);
    if (templateRecord.content.isEmpty()) return current;

    const QString begin = QStringLiteral("\\begin{document}");
    const QString end = QStringLiteral("\\end{document}");
    const int curBegin = current.indexOf(begin);
    const int curEnd = current.indexOf(end);
    if (curBegin < 0 || curEnd < curBegin) {
        if (summary) *summary = QStringLiteral("当前文档无正文环境，已载入完整起始稿");
        return fallback;
    }
    const int tplBegin = fallback.indexOf(begin);
    const int tplEnd = fallback.indexOf(end);
    if (tplBegin < 0 || tplEnd < tplBegin) {
        if (summary) *summary = QStringLiteral("模板无正文环境，已载入完整起始稿");
        return fallback;
    }

    const QString currentBody = current.mid(curBegin + begin.size(),
                                            curEnd - (curBegin + begin.size()));
    const QString templateBody = fallback.mid(tplBegin + begin.size(),
                                              tplEnd - (tplBegin + begin.size()));
    const QVector<HeadingBlock> currentHeadings = parseHeadings(currentBody);
    const QVector<HeadingBlock> templateHeadings = parseHeadings(templateBody);
    if (currentHeadings.isEmpty() || templateHeadings.isEmpty()) {
        const QString result = apply(current, templateRecord);
        if (summary) {
            *summary = currentHeadings.isEmpty()
                ? QStringLiteral("未识别到章节标题，已保留正文并套用模板导言区")
                : QStringLiteral("模板无可匹配章节，已保留正文并套用模板导言区");
        }
        return result;
    }

    // 摘要：用当前正文中的摘要替换模板示例摘要。
    QString bodyOut = templateBody.left(templateHeadings.first().start);
    const QString absBeginToken = QStringLiteral("\\begin{abstract}");
    const QString absEndToken = QStringLiteral("\\end{abstract}");
    const int curAbs = currentBody.indexOf(absBeginToken);
    const int curAbsEnd = curAbs >= 0 ? currentBody.indexOf(absEndToken, curAbs) : -1;
    const int tplAbs = bodyOut.indexOf(absBeginToken);
    const int tplAbsEnd = tplAbs >= 0 ? bodyOut.indexOf(absEndToken, tplAbs) : -1;
    if (curAbs >= 0 && curAbsEnd > curAbs && tplAbs >= 0 && tplAbsEnd > tplAbs) {
        bodyOut.replace(tplAbs + absBeginToken.size(),
                        tplAbsEnd - (tplAbs + absBeginToken.size()),
                        currentBody.mid(curAbs + absBeginToken.size(),
                                        curAbsEnd - (curAbs + absBeginToken.size())));
    }

    QVector<bool> currentUsed(currentHeadings.size(), false);
    int matched = 0;
    int cursor = templateHeadings.first().start;
    for (const HeadingBlock& tb : templateHeadings) {
        bodyOut += templateBody.mid(cursor, tb.bodyStart - cursor);
        int best = -1;
        for (int i = 0; i < currentHeadings.size(); ++i) {
            if (currentUsed.at(i)) continue;
            if (headingsMatch(currentHeadings.at(i).title, tb.title)) { best = i; break; }
        }
        if (best >= 0) {
            ++matched;
            const HeadingBlock& cb = currentHeadings.at(best);
            const QString content = trimmedBlock(currentBody, cb.bodyStart, cb.end);
            if (!content.isEmpty()) bodyOut += content + QStringLiteral("\n");
            for (int i = 0; i < currentHeadings.size(); ++i) {
                if (currentHeadings.at(i).start >= cb.start
                    && currentHeadings.at(i).start < cb.end) currentUsed[i] = true;
            }
        } else {
            bodyOut += templateBody.mid(tb.bodyStart, tb.end - tb.bodyStart);
        }
        cursor = tb.end;
    }
    bodyOut += templateBody.mid(cursor);

    // 未匹配章节按原文追加；参考文献命令若模板已有则不重复追加。
    const bool tplHasBib = templateBody.contains(QStringLiteral("\\bibliography{"))
        || templateBody.contains(QStringLiteral("\\begin{thebibliography}"));
    QString extras;
    for (int i = 0; i < currentHeadings.size(); ++i) {
        if (currentUsed.at(i)) continue;
        const HeadingBlock& cb = currentHeadings.at(i);
        const bool isBib = headingsMatch(cb.title, QStringLiteral("参考文献"));
        if (isBib && tplHasBib) continue;
        extras += trimmedBlock(currentBody, cb.start, cb.end) + QStringLiteral("\n\n");
    }
    if (!extras.isEmpty()) {
        const QString endToken = QStringLiteral("\\end{document}");
        const int pos = bodyOut.lastIndexOf(endToken);
        if (pos >= 0) bodyOut.insert(pos, extras);
        else bodyOut += extras;
    }

    if (summary) {
        *summary = QStringLiteral("识别 %1 个标题，匹配 %2 处，保留 %3 个原文章节")
            .arg(currentHeadings.size()).arg(matched)
            .arg(currentHeadings.size() - matched);
    }
    return fallback.left(tplBegin + begin.size()) + bodyOut + end + QStringLiteral("\n");
}

} // namespace convert
} // namespace paper
