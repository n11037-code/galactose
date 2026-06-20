#include "ollamaclient.h"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QUrl>
#include <utility>

OllamaClient::OllamaClient(QString host, QObject* parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_host(std::move(host)) {}

void OllamaClient::listModels() {
    QNetworkRequest req{QUrl(m_host + "/api/tags")};
    QNetworkReply* reply = m_nam->get(req);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit errorOccurred(reply->errorString());
            return;
        }
        const QJsonObject root = QJsonDocument::fromJson(reply->readAll()).object();
        QStringList models;
        for (const QJsonValue v : root.value("models").toArray())
            models << v.toObject().value("name").toString();
        emit modelsReady(models);
    });
}

void OllamaClient::sendChat(const QString& model,
                            const QJsonArray& messages,
                            double temperature,
                            int numCtx,
                            double topP) {
    if (m_chatReply)
        cancel();
    m_buffer.clear();

    QJsonObject options;
    options["temperature"] = temperature;
    options["num_ctx"]     = numCtx;
    options["top_p"]       = topP;

    QJsonObject body;
    body["model"]    = model;
    body["messages"] = messages;
    body["stream"]   = true;
    body["options"]  = options;

    QNetworkRequest req{QUrl(m_host + "/api/chat")};
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    m_chatReply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));

    connect(m_chatReply, &QNetworkReply::readyRead, this, [this]() {
        m_buffer.append(m_chatReply->readAll());
        int nl;
        while ((nl = m_buffer.indexOf('\n')) != -1) {
            const QByteArray line = m_buffer.left(nl);
            m_buffer.remove(0, nl + 1);
            if (line.trimmed().isEmpty())
                continue;

            const QJsonObject obj = QJsonDocument::fromJson(line).object();
            if (obj.isEmpty())
                continue;

            const QString content =
                obj.value("message").toObject().value("content").toString();
            if (!content.isEmpty())
                emit tokenReceived(content);

            if (obj.value("done").toBool()) {
                const int   promptTokens = obj.value("prompt_eval_count").toInt(0);
                const int   evalTokens   = obj.value("eval_count").toInt(0);
                const qint64 evalDur     =
                    obj.value("eval_duration").toVariant().toLongLong();
                emit statsReceived(promptTokens, evalTokens, evalDur);
            }
        }
    });

    connect(m_chatReply, &QNetworkReply::finished, this, [this]() {
        const auto err = m_chatReply->error();
        if (err != QNetworkReply::NoError &&
            err != QNetworkReply::OperationCanceledError) {
            emit errorOccurred(m_chatReply->errorString());
        }
        m_chatReply->deleteLater();
        m_chatReply = nullptr;
        emit responseComplete();
    });
}

void OllamaClient::cancel() {
    if (m_chatReply)
        m_chatReply->abort();
}
