#pragma once

#include <QMainWindow>
#include <QJsonArray>
#include <QJsonObject>

class OllamaClient;
class Store;
class Sidebar;
class ChatView;
class InputBar;
class InfoPanel;
class QComboBox;
class QLabel;
class QToolButton;
class QSplitter;
struct AttachedFile;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

protected:
    void dragEnterEvent(QDragEnterEvent* ev) override;
    void dragLeaveEvent(QDragLeaveEvent* ev) override;
    void dropEvent(QDropEvent* ev) override;

private:
    void startNewChat();
    void loadConversation(int id);
    void deleteConversation(int id);
    void reloadSidebar();
    void assignConversation(int convId, int projectId);
    void createProjectForConversation(int convId, const QString& name);
    void newProject(const QString& name);
    void deleteProject(int id);
    void onSend(const QString& text, const QList<AttachedFile>& files);
    void onToken(const QString& token);
    void onComplete();
    void onModels(const QStringList& models);
    void onError(const QString& message);
    void onStats(int promptTokens, int evalTokens, qint64 evalDurationNs);
    void openSettings();
    void openModelConfig();
    void saveCurrentConvSettings();
    QJsonObject currentSettings() const;
    QString     formatTokenCount(int n) const;
    void        updateStatsLabel();

    OllamaClient* m_client;
    Store*        m_store;

    Sidebar*    m_sidebar;
    ChatView*   m_chatView;
    InputBar*   m_inputBar;
    InfoPanel*  m_infoPanel;
    QSplitter*  m_splitter;
    QWidget*    m_mainArea;
    QWidget*    m_dragOverlay;

    QComboBox*   m_modelBox;
    QLabel*      m_statsLabel;
    QToolButton* m_sidebarToggleBtn;
    QToolButton* m_infoPanelBtn;

    // Current conversation state
    int        m_currentConvId = 0;
    QJsonArray m_history;
    QString    m_assistantBuf;
    bool       m_streaming       = false;
    bool       m_fetchingModels  = false;
    bool       m_connected       = false;

    // Session token totals
    int    m_sessionPromptTokens = 0;
    int    m_sessionEvalTokens   = 0;
    double m_lastTokPerSec       = 0.0;

    // Per-conversation model config
    double  m_temperature  = 0.7;
    int     m_numCtx       = 4096;
    double  m_topP         = 0.9;
    QString m_systemPrompt;
};
