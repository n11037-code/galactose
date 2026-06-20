#pragma once

#include <QWidget>
#include <QList>
#include <QString>

class QTextEdit;
class QPushButton;
class QHBoxLayout;

struct AttachedFile {
    QString name;
    QString path;
    qint64  size = 0;
};

class InputBar : public QWidget {
    Q_OBJECT
public:
    explicit InputBar(QWidget* parent = nullptr);

    void setSendEnabled(bool enabled);
    void addAttachment(const QString& filePath);

signals:
    void sendRequested(const QString& text, const QList<AttachedFile>& files);
    void interruptRequested();

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private slots:
    void onAttach();
    void onSend();
    void updateHeight();

private:
    void rebuildChips();
    void removeAttachment(const QString& path);

    QTextEdit*   m_input;
    QPushButton* m_sendBtn;
    QPushButton* m_interruptBtn;
    QPushButton* m_attachBtn;
    QWidget*     m_chipsWidget;
    QHBoxLayout* m_chipsLayout;
    QList<AttachedFile> m_files;
};
