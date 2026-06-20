#pragma once

#include <QObject>
#include <QList>
#include <QString>
#include <QJsonObject>
#include <QDateTime>

struct ConvRecord {
    int       id = 0;
    QString   title;
    QString   model;
    QJsonObject settings;   // temperature, num_ctx, top_p, system_prompt
    int       projectId = 0;  // 0 = unassigned (NULL in DB)
    QDateTime createdAt;
    QDateTime updatedAt;
};

struct ProjectRecord {
    int       id = 0;
    QString   name;
    QDateTime createdAt;
};

struct MsgRecord {
    int       id = 0;
    int       conversationId = 0;
    QString   role;         // user | assistant
    QString   content;
    QDateTime createdAt;
};

class Store : public QObject {
    Q_OBJECT
public:
    explicit Store(QObject* parent = nullptr);

    bool open();

    int  createConversation(const QString& title, const QString& model,
                            const QJsonObject& settings);
    void updateConversationTitle(int id, const QString& title);
    void updateConversationSettings(int id, const QJsonObject& settings);
    void updateConversationModel(int id, const QString& model);
    void touchConversation(int id);
    ConvRecord       getConversation(int id);
    QList<ConvRecord> listConversations();
    void             deleteConversation(int id);

    int              addMessage(int conversationId, const QString& role,
                                const QString& content);
    QList<MsgRecord> getMessages(int conversationId);

    // Projects
    int                  createProject(const QString& name);
    QList<ProjectRecord> listProjects();
    void                 deleteProject(int id);  // unassigns member chats, then removes project
    void                 setConversationProject(int convId, int projectId);  // 0 = unassign
};
