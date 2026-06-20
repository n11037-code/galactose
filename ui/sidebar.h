#pragma once

#include "store.h"
#include <QWidget>

class QListWidget;
class QListWidgetItem;
class QTreeWidget;
class QLabel;

class Sidebar : public QWidget {
    Q_OBJECT
public:
    explicit Sidebar(QWidget* parent = nullptr);

    // Rebuilds the whole sidebar (history list + projects tree) from DB state.
    void reload(const QList<ProjectRecord>& projects,
                const QList<ConvRecord>& convs);

    enum class ConnState { Disconnected, Connecting, Connected };
    void setConnectionState(ConnState state);

signals:
    void newChatRequested();
    void conversationSelected(int id);
    void conversationDeleteRequested(int id);
    // projectId 0 means unassign (move back to history).
    void assignConversation(int convId, int projectId);
    void createProjectForConversation(int convId, const QString& name);
    void newProjectRequested(const QString& name);
    void projectDeleteRequested(int id);

private:
    QWidget* makeChatRow(int convId, const QString& title, int currentProjectId);
    QWidget* makeProjectRow(int projId, const QString& name, int count);

    QListWidget* m_historyList;
    QTreeWidget* m_projectsTree;
    QLabel*      m_statusLabel;
    QList<ProjectRecord> m_projects;   // cached for the add-to-project menu
};
