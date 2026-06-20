#include "store.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QDir>
#include <QDebug>
#include <QVariant>
#include <QMetaType>

static QString dbPath() {
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + "/galactose.db";
}

static QSqlDatabase db() {
    return QSqlDatabase::database("ollama-qt");
}

Store::Store(QObject* parent) : QObject(parent) {}

bool Store::open() {
    QSqlDatabase d = QSqlDatabase::addDatabase("QSQLITE", "ollama-qt");
    d.setDatabaseName(dbPath());
    if (!d.open()) {
        qWarning() << "Store: cannot open DB:" << d.lastError().text();
        return false;
    }
    QSqlQuery q(d);
    q.exec(R"(CREATE TABLE IF NOT EXISTS conversations (
        id         INTEGER PRIMARY KEY AUTOINCREMENT,
        title      TEXT,
        model      TEXT,
        settings   TEXT,
        created_at TEXT,
        updated_at TEXT
    ))");
    q.exec(R"(CREATE TABLE IF NOT EXISTS messages (
        id              INTEGER PRIMARY KEY AUTOINCREMENT,
        conversation_id INTEGER REFERENCES conversations(id),
        role            TEXT,
        content         TEXT,
        created_at      TEXT
    ))");
    q.exec(R"(CREATE TABLE IF NOT EXISTS projects (
        id         INTEGER PRIMARY KEY AUTOINCREMENT,
        name       TEXT,
        created_at TEXT
    ))");

    // Migration: add project_id to an existing conversations table that
    // predates the projects feature. CREATE TABLE IF NOT EXISTS won't add a
    // column, so check the schema first and ALTER only when it's missing.
    bool hasProjectId = false;
    QSqlQuery info(d);
    info.exec("PRAGMA table_info(conversations)");
    while (info.next()) {
        if (info.value(1).toString() == "project_id") {
            hasProjectId = true;
            break;
        }
    }
    if (!hasProjectId)
        q.exec("ALTER TABLE conversations ADD COLUMN project_id INTEGER");

    return true;
}

int Store::createConversation(const QString& title, const QString& model,
                               const QJsonObject& settings) {
    QSqlQuery q(db());
    q.prepare("INSERT INTO conversations (title,model,settings,created_at,updated_at) "
              "VALUES (?,?,?,?,?)");
    const QString now = QDateTime::currentDateTime().toString(Qt::ISODate);
    q.addBindValue(title);
    q.addBindValue(model);
    q.addBindValue(
        QString::fromUtf8(QJsonDocument(settings).toJson(QJsonDocument::Compact)));
    q.addBindValue(now);
    q.addBindValue(now);
    q.exec();
    return q.lastInsertId().toInt();
}

void Store::updateConversationTitle(int id, const QString& title) {
    QSqlQuery q(db());
    q.prepare("UPDATE conversations SET title=?,updated_at=? WHERE id=?");
    q.addBindValue(title);
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.addBindValue(id);
    q.exec();
}

void Store::updateConversationSettings(int id, const QJsonObject& settings) {
    QSqlQuery q(db());
    q.prepare("UPDATE conversations SET settings=?,updated_at=? WHERE id=?");
    q.addBindValue(
        QString::fromUtf8(QJsonDocument(settings).toJson(QJsonDocument::Compact)));
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.addBindValue(id);
    q.exec();
}

void Store::updateConversationModel(int id, const QString& model) {
    QSqlQuery q(db());
    q.prepare("UPDATE conversations SET model=?,updated_at=? WHERE id=?");
    q.addBindValue(model);
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.addBindValue(id);
    q.exec();
}

void Store::touchConversation(int id) {
    QSqlQuery q(db());
    q.prepare("UPDATE conversations SET updated_at=? WHERE id=?");
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.addBindValue(id);
    q.exec();
}

static ConvRecord rowToConv(QSqlQuery& q) {
    ConvRecord r;
    r.id    = q.value("id").toInt();
    r.title = q.value("title").toString();
    r.model = q.value("model").toString();
    r.settings =
        QJsonDocument::fromJson(q.value("settings").toString().toUtf8()).object();
    r.projectId = q.value("project_id").toInt();  // NULL -> 0 (unassigned)
    r.createdAt =
        QDateTime::fromString(q.value("created_at").toString(), Qt::ISODate);
    r.updatedAt =
        QDateTime::fromString(q.value("updated_at").toString(), Qt::ISODate);
    return r;
}

ConvRecord Store::getConversation(int id) {
    QSqlQuery q(db());
    q.prepare("SELECT * FROM conversations WHERE id=?");
    q.addBindValue(id);
    q.exec();
    if (q.next())
        return rowToConv(q);
    return {};
}

QList<ConvRecord> Store::listConversations() {
    QSqlQuery q("SELECT * FROM conversations ORDER BY updated_at DESC", db());
    QList<ConvRecord> list;
    while (q.next())
        list << rowToConv(q);
    return list;
}

void Store::deleteConversation(int id) {
    QSqlQuery q(db());
    q.prepare("DELETE FROM messages WHERE conversation_id=?");
    q.addBindValue(id);
    q.exec();
    q.prepare("DELETE FROM conversations WHERE id=?");
    q.addBindValue(id);
    q.exec();
}

int Store::addMessage(int conversationId, const QString& role,
                       const QString& content) {
    QSqlQuery q(db());
    q.prepare("INSERT INTO messages (conversation_id,role,content,created_at) "
              "VALUES (?,?,?,?)");
    q.addBindValue(conversationId);
    q.addBindValue(role);
    q.addBindValue(content);
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.exec();
    touchConversation(conversationId);
    return q.lastInsertId().toInt();
}

QList<MsgRecord> Store::getMessages(int conversationId) {
    QSqlQuery q(db());
    q.prepare("SELECT * FROM messages WHERE conversation_id=? ORDER BY id ASC");
    q.addBindValue(conversationId);
    q.exec();
    QList<MsgRecord> list;
    while (q.next()) {
        MsgRecord r;
        r.id             = q.value("id").toInt();
        r.conversationId = q.value("conversation_id").toInt();
        r.role           = q.value("role").toString();
        r.content        = q.value("content").toString();
        r.createdAt      =
            QDateTime::fromString(q.value("created_at").toString(), Qt::ISODate);
        list << r;
    }
    return list;
}

int Store::createProject(const QString& name) {
    QSqlQuery q(db());
    q.prepare("INSERT INTO projects (name,created_at) VALUES (?,?)");
    q.addBindValue(name);
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.exec();
    return q.lastInsertId().toInt();
}

QList<ProjectRecord> Store::listProjects() {
    QSqlQuery q("SELECT * FROM projects ORDER BY name COLLATE NOCASE ASC", db());
    QList<ProjectRecord> list;
    while (q.next()) {
        ProjectRecord r;
        r.id        = q.value("id").toInt();
        r.name      = q.value("name").toString();
        r.createdAt =
            QDateTime::fromString(q.value("created_at").toString(), Qt::ISODate);
        list << r;
    }
    return list;
}

void Store::deleteProject(int id) {
    QSqlQuery q(db());
    q.prepare("UPDATE conversations SET project_id=NULL WHERE project_id=?");
    q.addBindValue(id);
    q.exec();
    q.prepare("DELETE FROM projects WHERE id=?");
    q.addBindValue(id);
    q.exec();
}

void Store::setConversationProject(int convId, int projectId) {
    QSqlQuery q(db());
    q.prepare("UPDATE conversations SET project_id=?,updated_at=? WHERE id=?");
    // 0 means unassign -> store NULL, not the integer 0.
    if (projectId == 0)
        q.addBindValue(QVariant(QMetaType(QMetaType::Int)));  // NULL
    else
        q.addBindValue(projectId);
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.addBindValue(convId);
    q.exec();
}
