#ifndef PYTHONSYNTAXHIGHLIGHTER_H
#define PYTHONSYNTAXHIGHLIGHTER_H

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

/*!*********************************************************************************************************************
 * \brief Lightweight Python highlighter for Command Line and Messages ``>>>`` echoes.
 **********************************************************************************************************************/
class PythonSyntaxHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT

public:
    /*! \param promptLinesOnly When true, only highlight lines starting with ``>>> `` / ``... `` (Messages log). */
    explicit PythonSyntaxHighlighter(QTextDocument *parent = nullptr, bool promptLinesOnly = false);

protected:
    void highlightBlock(const QString &text) override;

private:
    void highlightPythonSlice(const QString &text, int offset);

    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };
    QVector<Rule> m_rules;
    QTextCharFormat m_comment;
    QTextCharFormat m_string;
    QTextCharFormat m_prompt;
    bool m_promptLinesOnly = false;
};

#endif // PYTHONSYNTAXHIGHLIGHTER_H
