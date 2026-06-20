#include "chatview.h"

#include <QVBoxLayout>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QScrollBar>
#include <QTimer>
#include <QColor>
#include <QFont>
#include <QUrl>
#include <QApplication>
#include <QClipboard>

static const char* kThrobberFrames[] = {
    "| ", "/ ", "- ", "\\ "
};
static constexpr int kThrobberCount = 4;

ChatView::ChatView(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_text = new QTextBrowser();
    m_text->setOpenLinks(false);
    QFont f = m_text->font();
    f.setFamilies({"Consolas", "Courier New", "Menlo", "monospace"});
    m_text->setFont(f);
    layout->addWidget(m_text, 1);

    connect(m_text, &QTextBrowser::anchorClicked, this,
        [this](const QUrl& url) {
            if (url.scheme() == "copy")
                QApplication::clipboard()->setText(
                    m_msgContents.value(url.path().toInt()));
        });

    m_throbberTimer = new QTimer(this);
    m_throbberTimer->setInterval(120);
    connect(m_throbberTimer, &QTimer::timeout, this, &ChatView::tickThrobber);
}

void ChatView::scrollToBottom() {
    m_text->verticalScrollBar()->setValue(
        m_text->verticalScrollBar()->maximum());
}

void ChatView::clear() {
    m_text->clear();
    m_throbberTimer->stop();
    m_throbberPos           = -1;
    m_throbberFrame         = 0;
    m_inAssistant           = false;
    m_firstToken            = false;
    m_assistantContentStart = -1;
    m_currentContent.clear();
    m_msgIndex    = 0;
    m_msgContents.clear();
}

void ChatView::loadMessages(const QList<MsgRecord>& messages, const QString& modelName) {
    clear();
    for (const auto& msg : messages) {
        if (msg.role == "user")
            appendUserMessage(msg.content);
        else if (msg.role == "assistant") {
            beginAssistantMessage(modelName);
            appendAssistantToken(msg.content);
            endAssistantMessage();
        }
    }
}

void ChatView::appendUserMessage(const QString& text) {
    QTextCursor cur = m_text->textCursor();
    cur.movePosition(QTextCursor::End);

    QTextCharFormat prefixFmt;
    prefixFmt.setForeground(QColor("#1976D2"));
    prefixFmt.setFontWeight(QFont::Bold);
    cur.insertText("user>>> ", prefixFmt);

    QTextCharFormat bodyFmt;
    cur.insertText(text + "\n", bodyFmt);

    m_text->setTextCursor(cur);
    scrollToBottom();
}

void ChatView::beginAssistantMessage(const QString& modelName) {
    m_inAssistant = true;
    m_firstToken  = true;

    QTextCursor cur = m_text->textCursor();
    cur.movePosition(QTextCursor::End);

    QTextCharFormat prefixFmt;
    prefixFmt.setForeground(QColor("#388E3C"));
    prefixFmt.setFontWeight(QFont::Bold);
    const QString prefix = (modelName.isEmpty() ? "assistant" : modelName) + ">>> ";
    cur.insertText(prefix, prefixFmt);

    m_assistantContentStart = cur.position();
    m_currentContent.clear();

    // Insert throbber placeholder
    QTextCharFormat throbFmt;
    throbFmt.setForeground(QColor("#888888"));
    cur.insertText(kThrobberFrames[0], throbFmt);

    m_throbberPos   = cur.position() - 2;
    m_throbberFrame = 0;

    m_text->setTextCursor(cur);
    scrollToBottom();

    m_throbberTimer->start();
}

void ChatView::appendAssistantToken(const QString& token) {
    if (!m_inAssistant)
        return;

    if (m_firstToken) {
        // Stop throbber and remove it before writing real text
        m_throbberTimer->stop();
        if (m_throbberPos >= 0) {
            QTextCursor del = m_text->textCursor();
            del.setPosition(m_throbberPos);
            del.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
            del.removeSelectedText();
            m_throbberPos = -1;
        }
        m_firstToken = false;
    }

    m_currentContent += token;

    QTextCursor cur = m_text->textCursor();
    cur.movePosition(QTextCursor::End);

    QTextCharFormat bodyFmt;
    cur.insertText(token, bodyFmt);

    m_text->setTextCursor(cur);
    scrollToBottom();
}

void ChatView::endAssistantMessage() {
    if (!m_inAssistant)
        return;

    // Remove throbber if present (cancelled before any tokens)
    m_throbberTimer->stop();
    if (m_throbberPos >= 0) {
        QTextCursor del = m_text->textCursor();
        del.setPosition(m_throbberPos);
        del.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
        del.removeSelectedText();
        m_throbberPos = -1;
    }

    m_inAssistant = false;
    m_firstToken  = false;

    // Re-render the streamed plain text as markdown in place
    if (m_assistantContentStart >= 0 && !m_currentContent.isEmpty()) {
        QTextCursor sel = m_text->textCursor();
        sel.setPosition(m_assistantContentStart);
        sel.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
        sel.removeSelectedText();

        QTextDocument mdDoc;
        mdDoc.setDefaultFont(m_text->font());  // inherit the chat font
        mdDoc.setMarkdown(m_currentContent, QTextDocument::MarkdownDialectGitHub);
        sel.insertHtml(mdDoc.toHtml());

        // Append an unobtrusive copy link
        m_msgContents[m_msgIndex] = m_currentContent;
        QTextCursor end = m_text->textCursor();
        end.movePosition(QTextCursor::End);
        end.insertHtml(
            QString("<a href='copy:%1'>"
                    "<span style='color:#888888;font-size:small;'> [copy]</span>"
                    "</a>").arg(m_msgIndex));
        ++m_msgIndex;
    }

    m_currentContent.clear();
    m_assistantContentStart = -1;

    QTextCursor cur = m_text->textCursor();
    cur.movePosition(QTextCursor::End);
    QTextCharFormat bodyFmt;
    cur.insertText("\n", bodyFmt);

    m_text->setTextCursor(cur);
    scrollToBottom();
}

void ChatView::appendError(const QString& text) {
    QTextCursor cur = m_text->textCursor();
    cur.movePosition(QTextCursor::End);

    QTextCharFormat fmt;
    fmt.setForeground(QColor("#C62828"));
    cur.insertText("[error] " + text + "\n", fmt);

    m_text->setTextCursor(cur);
    scrollToBottom();
}

void ChatView::tickThrobber() {
    if (m_throbberPos < 0)
        return;

    m_throbberFrame = (m_throbberFrame + 1) % kThrobberCount;

    QTextCursor cur = m_text->textCursor();
    cur.setPosition(m_throbberPos);
    cur.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);

    QTextCharFormat throbFmt;
    throbFmt.setForeground(QColor("#888888"));
    cur.insertText(kThrobberFrames[m_throbberFrame], throbFmt);

    m_throbberPos = cur.position() - 2;

    scrollToBottom();
}
