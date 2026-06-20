#pragma once

#include <QDialog>

class QLineEdit;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(const QString& currentHost, QWidget* parent = nullptr);
    QString host() const;

private:
    QLineEdit* m_hostEdit;
};
