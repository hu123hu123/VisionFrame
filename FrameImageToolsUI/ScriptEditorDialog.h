#pragma once

#include <QDialog>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

namespace Ui {
class ScriptEditorDialog;
}

// C# 脚本编辑区：行号 + 语法高亮 + 等宽字体
class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit CodeEditor(QWidget* parent = nullptr);

    void lineNumberAreaPaintEvent(QPaintEvent* event);
    int  lineNumberAreaWidth() const;

protected:
    void resizeEvent(QResizeEvent* e) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect& rect, int dy);
    void highlightCurrentLine();

private:
    QWidget* m_lineNumberArea{ nullptr };
};

// C# 语法高亮：关键字 / 类型 / 字符串 / 注释 / 数字 / 预处理
class CSharpHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit CSharpHighlighter(QTextDocument* doc);

protected:
    void highlightBlock(const QString& text) override;

private:
    struct Rule
    {
        QRegularExpression pattern;
        QTextCharFormat    format;
    };
    QVector<Rule>          m_rules;
    QRegularExpression     m_commentStart;
    QRegularExpression     m_commentEnd;
    QTextCharFormat        m_commentFormat;
};

// 脚本编辑器弹窗：编辑的是**工具里存的脚本内容**（随工程保存）。
// 「导入」从 .csx 文件读入，「另存为」导出成文件，两者都不改变"内容随工具保存"这个前提。
class ScriptEditorDialog : public QDialog
{
    Q_OBJECT
public:
    // code：工具里的脚本内容；sourcePath：上次导入/另存为的文件（可为空）
    ScriptEditorDialog(const QString& code, const QString& sourcePath, QWidget* parent = nullptr);
    ~ScriptEditorDialog() override;

    QString code() const;
    QString importedPath() const { return m_sourcePath; } // 导入/另存为后的文件路径

private:
    void importFromFile();
    void exportToFile();
    void openExternal();
    void updateStatus();

    Ui::ScriptEditorDialog* ui{ nullptr };
    QString             m_sourcePath;
    CSharpHighlighter*  m_highlighter{ nullptr };
};
