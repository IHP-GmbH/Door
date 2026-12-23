#include "pythonsyntaxhighlighter.h"

#include <QColor>
#include <QFont>

PythonSyntaxHighlighter::PythonSyntaxHighlighter(QTextDocument *parent, bool promptLinesOnly)
    : QSyntaxHighlighter(parent)
    , m_promptLinesOnly(promptLinesOnly)
{
    QTextCharFormat keyword;
    keyword.setForeground(QColor(QStringLiteral("#8250df")));
    keyword.setFontWeight(QFont::Bold);

    QTextCharFormat builtin;
    builtin.setForeground(QColor(QStringLiteral("#0550ae")));

    QTextCharFormat number;
    number.setForeground(QColor(QStringLiteral("#953800")));

    m_comment.setForeground(QColor(QStringLiteral("#6e7781")));
    m_string.setForeground(QColor(QStringLiteral("#0a3069")));
    m_prompt.setForeground(QColor(QStringLiteral("#6e7781")));
    m_prompt.setFontWeight(QFont::Bold);

    const QStringList keywords = {
        QStringLiteral("\\band\\b"),     QStringLiteral("\\bas\\b"),       QStringLiteral("\\bassert\\b"),
        QStringLiteral("\\bbreak\\b"),   QStringLiteral("\\bclass\\b"),    QStringLiteral("\\bcontinue\\b"),
        QStringLiteral("\\bdef\\b"),     QStringLiteral("\\bdel\\b"),      QStringLiteral("\\belif\\b"),
        QStringLiteral("\\belse\\b"),    QStringLiteral("\\bexcept\\b"),   QStringLiteral("\\bfinally\\b"),
        QStringLiteral("\\bfor\\b"),     QStringLiteral("\\bfrom\\b"),     QStringLiteral("\\bglobal\\b"),
        QStringLiteral("\\bif\\b"),      QStringLiteral("\\bimport\\b"),   QStringLiteral("\\bin\\b"),
        QStringLiteral("\\bis\\b"),      QStringLiteral("\\blambda\\b"),   QStringLiteral("\\bnonlocal\\b"),
        QStringLiteral("\\bnot\\b"),     QStringLiteral("\\bor\\b"),       QStringLiteral("\\bpass\\b"),
        QStringLiteral("\\braise\\b"),   QStringLiteral("\\breturn\\b"),   QStringLiteral("\\btry\\b"),
        QStringLiteral("\\bwhile\\b"),   QStringLiteral("\\bwith\\b"),     QStringLiteral("\\byield\\b"),
        QStringLiteral("\\bNone\\b"),    QStringLiteral("\\bTrue\\b"),     QStringLiteral("\\bFalse\\b"),
    };
    for (const QString &pat : keywords) {
        m_rules.push_back({QRegularExpression(pat), keyword});
    }

    const QStringList builtins = {
        QStringLiteral("\\broom\\b"), QStringLiteral("\\bload\\b"), QStringLiteral("\\bdefine\\b"),
        QStringLiteral("\\bundefine\\b"), QStringLiteral("\\bget_path\\b"), QStringLiteral("\\bselect\\b"),
        QStringLiteral("\\bcopy_library\\b"), QStringLiteral("\\bcopy_cell\\b"), QStringLiteral("\\bcopy_view\\b"),
        QStringLiteral("\\bpaste_library\\b"), QStringLiteral("\\bpaste_cell\\b"), QStringLiteral("\\bpaste_view\\b"),
        QStringLiteral("\\bdelete_library\\b"), QStringLiteral("\\bdelete_cell\\b"), QStringLiteral("\\bdelete_view\\b"),
        QStringLiteral("\\brename_library\\b"), QStringLiteral("\\brename_cell\\b"), QStringLiteral("\\brename_view\\b"),
        QStringLiteral("\\bcreate_library\\b"), QStringLiteral("\\bcreate_cell\\b"),
        QStringLiteral("\\bcreate_view\\b"), QStringLiteral("\\breplay\\b"),
        QStringLiteral("\\bcategory_create\\b"), QStringLiteral("\\bcategory_set_cells\\b"),
        QStringLiteral("\\bcategory_rename\\b"), QStringLiteral("\\bcategory_delete\\b"),
        QStringLiteral("\\bhierarchy_walk\\b"), QStringLiteral("\\bcopy_wizard\\b"),
        QStringLiteral("\\bchange_references\\b"), QStringLiteral("\\bdelete_by_view\\b"),
        QStringLiteral("\\bprint\\b"), QStringLiteral("\\blen\\b"),
        QStringLiteral("\\brange\\b"), QStringLiteral("\\blist\\b"), QStringLiteral("\\bdict\\b"),
        QStringLiteral("\\bstr\\b"), QStringLiteral("\\bint\\b"), QStringLiteral("\\bfloat\\b"),
        QStringLiteral("\\btype\\b"), QStringLiteral("\\bisinstance\\b"), QStringLiteral("\\bhasattr\\b"),
        QStringLiteral("\\bgetattr\\b"), QStringLiteral("\\bsetattr\\b"), QStringLiteral("\\bopen\\b"),
    };
    for (const QString &pat : builtins) {
        m_rules.push_back({QRegularExpression(pat), builtin});
    }

    m_rules.push_back({QRegularExpression(QStringLiteral(R"(\b[0-9]+(?:\.[0-9]+)?\b)")), number});
}

void PythonSyntaxHighlighter::highlightBlock(const QString &text)
{
    int offset = 0;
    if (m_promptLinesOnly) {
        if (text.startsWith(QLatin1String(">>> ")) || text.startsWith(QLatin1String("... "))) {
            setFormat(0, 4, m_prompt);
            offset = 4;
        } else {
            return; // plain log / errors stay unstyled
        }
    }
    highlightPythonSlice(text, offset);
}

void PythonSyntaxHighlighter::highlightPythonSlice(const QString &text, int offset)
{
    const QString code = text.mid(offset);

    for (const Rule &rule : m_rules) {
        auto it = rule.pattern.globalMatch(code);
        while (it.hasNext()) {
            const auto m = it.next();
            setFormat(offset + m.capturedStart(), m.capturedLength(), rule.format);
        }
    }

    static const QRegularExpression stringRe(
        QStringLiteral(R"((?:'''[\s\S]*?'''|"""[\s\S]*?"""|'(?:\\.|[^'\\])*'|"(?:\\.|[^"\\])*"))"));
    auto sit = stringRe.globalMatch(code);
    while (sit.hasNext()) {
        const auto m = sit.next();
        setFormat(offset + m.capturedStart(), m.capturedLength(), m_string);
    }

    static const QRegularExpression commentRe(QStringLiteral(R"(#[^\n]*)"));
    auto cit = commentRe.globalMatch(code);
    while (cit.hasNext()) {
        const auto m = cit.next();
        if (format(offset + m.capturedStart()) == m_string) {
            continue;
        }
        setFormat(offset + m.capturedStart(), m.capturedLength(), m_comment);
    }
}
