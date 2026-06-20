#pragma once

#include "store.h"
#include <QHash>
#include <QWidget>

class QTextBrowser;
class QTimer;

class ChatView : public QWidget {
    Q_OBJECT
public:
    explicit ChatView(QWidget* parent = nullptr);

    void clear();
    void loadMessages(const QList<MsgRecord>& messages, const QString& modelName = QString());
    void appendUserMessage(const QString& text);
    void beginAssistantMessage(const QString& modelName);
    void appendAssistantToken(const QString& token);
    void endAssistantMessage();
    void appendError(const QString& text);

private:
    void scrollToBottom();
    void tickThrobber();

    QTextBrowser*       m_text;
    QTimer*             m_throbberTimer;
    int                 m_throbberPos           = -1;
    int                 m_throbberFrame         = 0;
    bool                m_inAssistant           = false;
    bool                m_firstToken            = false;

    // Markdown rendering + copy-link support
    int                 m_assistantContentStart = -1;
    QString             m_currentContent;
    int                 m_msgIndex              = 0;
    QHash<int, QString> m_msgContents;
};
