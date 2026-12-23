#include "ScriptEditorDialog.h"
#include "ui_ScriptEditorDialog.h"

#include <QDesktopServices>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QShortcut>
#include <QTextBlock>
#include <QUrl>
#include <QVBoxLayout>

// ---------------------------------------------------------------------------
// 行号区
// ---------------------------------------------------------------------------
namespace {

class LineNumberArea : public QWidget
{
public:
    explicit LineNumberArea(CodeEditor* editor)
        : QWidget(editor), m_editor(editor)
    {
    }

    QSize sizeHint() const override { return QSize(m_editor->lineNumberAreaWidth(), 0); }

protected:
    void paintEvent(QPaintEvent* e) override { m_editor->lineNumberAreaPaintEvent(e); }

private:
    CodeEditor* m_editor;
};

QFont monoFont()
{
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    f.setPointSize(10);
    return f;
}

} // namespace

// ---------------------------------------------------------------------------
// CodeEditor
// ---------------------------------------------------------------------------
CodeEditor::CodeEditor(QWidget* parent)
    : QPlainTextEdit(parent)
{
    m_lineNumberArea = new LineNumberArea(this);

    setFont(monoFont());
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setTabStopDistance(4 * fontMetrics().horizontalAdvance(QLatin1Char(' ')));

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::highlightCurrentLine);

    updateLineNumberAreaWidth(0);
    highlightCurrentLine();
}

int CodeEditor::lineNumberAreaWidth() const
{
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10)
    {
        max /= 10;
        ++digits;
    }
    return 10 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void CodeEditor::updateLineNumberAreaWidth(int)
{
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect& rect, int dy)
{
    if (dy)
        m_lineNumberArea->scroll(0, dy);
    else
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());

    if (rect.contains(viewport()->rect()))
        updateLineNumberAreaWidth(0);
}

void CodeEditor::resizeEvent(QResizeEvent* e)
{
    QPlainTextEdit::resizeEvent(e);
    const QRect cr = contentsRect();
    m_lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditor::highlightCurrentLine()
{
    QList<QTextEdit::ExtraSelection> extra;
    if (!isReadOnly())
    {
        QTextEdit::ExtraSelection sel;
        sel.format.setBackground(QColor(0xf2, 0xf6, 0xfc));
        sel.format.setProperty(QTextFormat::FullWidthSelection, true);
        sel.cursor = textCursor();
        sel.cursor.clearSelection();
        extra.append(sel);
    }
    setExtraSelections(extra);
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent* event)
{
    QPainter p(m_lineNumberArea);
    p.fillRect(event->rect(), QColor(0xf5, 0xf5, 0xf5));

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    p.setPen(QColor(0x99, 0x99, 0x99));
    while (block.isValid() && top <= event->rect().bottom())
    {
        if (block.isVisible() && bottom >= event->rect().top())
            p.drawText(0, top, m_lineNumberArea->width() - 6, fontMetrics().height(),
                Qt::AlignRight, QString::number(blockNumber + 1));

        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

// ---------------------------------------------------------------------------
// C# 语法高亮
// ---------------------------------------------------------------------------
CSharpHighlighter::CSharpHighlighter(QTextDocument* doc)
    : QSyntaxHighlighter(doc)
{
    // 关键字（蓝色加粗）
    QTextCharFormat kw;
    kw.setForeground(QColor(0x00, 0x33, 0xb3));
    kw.setFontWeight(QFont::Bold);
    const QStringList keywords = {
        "abstract", "as", "base", "bool", "break", "byte", "case", "catch", "char", "checked",
        "class", "const", "continue", "decimal", "default", "delegate", "do", "double", "else",
        "enum", "event", "explicit", "extern", "false", "finally", "fixed", "float", "for",
        "foreach", "goto", "if", "implicit", "in", "int", "interface", "internal", "is", "lock",
        "long", "namespace", "new", "null", "object", "operator", "out", "override", "params",
        "private", "protected", "public", "readonly", "ref", "return", "sbyte", "sealed", "short",
        "sizeof", "stackalloc", "static", "string", "struct", "switch", "this", "throw", "true",
        "try", "typeof", "uint", "ulong", "unchecked", "unsafe", "ushort", "using", "virtual",
        "void", "volatile", "while", "var", "dynamic", "async", "await", "nameof"
    };
    for (const QString& k : keywords)
        m_rules.append({ QRegularExpression(QStringLiteral("\\b%1\\b").arg(k)), kw });

    // 数字（青绿）
    QTextCharFormat num;
    num.setForeground(QColor(0x09, 0x86, 0x58));
    m_rules.append({ QRegularExpression(QStringLiteral("\\b\\d+(\\.\\d+)?([eE][+-]?\\d+)?\\b")), num });

    // 字符串（棕红）
    QTextCharFormat str;
    str.setForeground(QColor(0xa3, 0x15, 0x15));
    m_rules.append({ QRegularExpression(QStringLiteral("\"[^\"\\\\]*(\\\\.[^\"\\\\]*)*\"")), str });

    // 字符字面量
    m_rules.append({ QRegularExpression(QStringLiteral("'[^']*'")), str });

    // 单行注释（绿灰）
    m_commentFormat.setForeground(QColor(0x60, 0x8b, 0x4e));
    m_rules.append({ QRegularExpression(QStringLiteral("//[^\n]*")), m_commentFormat });

    // 多行注释 /* ... */
    m_commentStart = QRegularExpression(QStringLiteral("/\\*"));
    m_commentEnd = QRegularExpression(QStringLiteral("\\*/"));

    // 预处理指令
    QTextCharFormat pre;
    pre.setForeground(QColor(0x80, 0x80, 0x80));
    m_rules.append({ QRegularExpression(QStringLiteral("^\\s*#\\w+")), pre });
}

void CSharpHighlighter::highlightBlock(const QString& text)
{
    for (const Rule& r : m_rules)
    {
        auto it = r.pattern.globalMatch(text);
        while (it.hasNext())
        {
            const auto m = it.next();
            setFormat(m.capturedStart(), m.capturedLength(), r.format);
        }
    }

    // 多行注释跨 block 状态
    setCurrentBlockState(0);
    int startIndex = 0;
    if (previousBlockState() != 1)
        startIndex = text.indexOf(m_commentStart);

    while (startIndex >= 0)
    {
        const auto match = m_commentEnd.match(text, startIndex);
        int commentLength = 0;
        if (!match.hasMatch())
        {
            setCurrentBlockState(1);
            commentLength = text.length() - startIndex;
        }
        else
        {
            commentLength = match.capturedEnd() - startIndex;
        }
        setFormat(startIndex, commentLength, m_commentFormat);
        startIndex = text.indexOf(m_commentStart, startIndex + commentLength);
    }
}

// ---------------------------------------------------------------------------
// ScriptEditorDialog
// ---------------------------------------------------------------------------
ScriptEditorDialog::ScriptEditorDialog(const QString& code, const QString& sourcePath, QWidget* parent)
    : QDialog(parent)
    , ui(new Ui::ScriptEditorDialog)
    , m_sourcePath(sourcePath)
{
    ui->setupUi(this);

    m_highlighter = new CSharpHighlighter(ui->m_editor->document());
    ui->m_editor->setPlainText(code);

    connect(ui->m_importBtn, &QPushButton::clicked, this, [this]() { importFromFile(); });
    connect(ui->m_exportBtn, &QPushButton::clicked, this, [this]() { exportToFile(); });
    connect(ui->m_extBtn, &QPushButton::clicked, this, [this]() { openExternal(); });
    connect(ui->m_okBtn, &QPushButton::clicked, this, &QDialog::accept);
    connect(ui->m_editor->document(), &QTextDocument::modificationChanged, this,
        [this](bool) { updateStatus(); });

    auto* saveShortcut = new QShortcut(QKeySequence::Save, this);
    connect(saveShortcut, &QShortcut::activated, this, [this]() { exportToFile(); });

    updateStatus();
}

ScriptEditorDialog::~ScriptEditorDialog()
{
    delete ui;
}

QString ScriptEditorDialog::code() const
{
    return ui->m_editor ? ui->m_editor->toPlainText() : QString();
}

void ScriptEditorDialog::updateStatus()
{
    const bool dirty = ui->m_editor->document()->isModified();
    const QString src = m_sourcePath.isEmpty()
        ? QString::fromUtf8("未关联文件")
        : QFileInfo(m_sourcePath).fileName();

    ui->m_status->setText(QString::fromUtf8("%1%2").arg(dirty ? QString::fromUtf8("● ") : QString(), src));
    ui->m_status->setStyleSheet(dirty ? QStringLiteral("color:#c0392b;") : QStringLiteral("color:#777;"));
}

void ScriptEditorDialog::importFromFile()
{
    const QString f = QFileDialog::getOpenFileName(this, QString::fromUtf8("导入脚本"),
        QFileInfo(m_sourcePath).absolutePath(),
        QString::fromUtf8("C# 脚本 (*.csx *.cs);;所有文件 (*)"));
    if (f.isEmpty())
        return;

    QFile in(f);
    if (!in.open(QIODevice::ReadOnly))
    {
        QMessageBox::warning(this, QString::fromUtf8("导入失败"),
            QString::fromUtf8("无法读取：%1").arg(f));
        return;
    }
    ui->m_editor->setPlainText(QString::fromUtf8(in.readAll()));
    m_sourcePath = f;
    updateStatus();
}

void ScriptEditorDialog::exportToFile()
{
    const QString suggested = m_sourcePath.isEmpty()
        ? QStringLiteral("script.csx")
        : m_sourcePath;

    const QString f = QFileDialog::getSaveFileName(this, QString::fromUtf8("另存为"),
        suggested, QString::fromUtf8("C# 脚本 (*.csx)"));
    if (f.isEmpty())
        return;

    QFile out(f);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        QMessageBox::warning(this, QString::fromUtf8("另存为失败"),
            QString::fromUtf8("无法写入：%1").arg(f));
        return;
    }
    out.write(ui->m_editor->toPlainText().toUtf8());
    out.close();

    m_sourcePath = f;
    ui->m_editor->document()->setModified(false);
    updateStatus();
}

void ScriptEditorDialog::openExternal()
{
    if (m_sourcePath.isEmpty() || !QFile::exists(m_sourcePath))
    {
        QMessageBox::information(this, QString::fromUtf8("外部打开"),
            QString::fromUtf8("还没有关联文件。先用「另存为」导出一个。"));
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_sourcePath));
}
