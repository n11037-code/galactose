#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QJsonArray>
#include <QByteArray>

class QNetworkAccessManager;
class QNetworkReply;

class OllamaClient : public QObject {
    Q_OBJECT
public:
    explicit OllamaClient(QString host = "http://127.0.0.1:11434",
                          QObject* parent = nullptr);

    void setHost(const QString& host) { m_host = host; }
    QString host() const { return m_host; }

    void listModels();

    void sendChat(const QString& model,
                  const QJsonArray& messages,
                  double temperature,
                  int numCtx,
                  double topP = 0.9);

    void cancel();

    bool isStreaming() const { return m_chatReply != nullptr; }

signals:
    void modelsReady(const QStringList& models);
    void tokenReceived(const QString& token);
    void responseComplete();
    void errorOccurred(const QString& message);
    void statsReceived(int promptTokens, int evalTokens, qint64 evalDurationNs);

private:
    QNetworkAccessManager* m_nam;
    QNetworkReply* m_chatReply = nullptr;
    QString m_host;
    QByteArray m_buffer;
};
