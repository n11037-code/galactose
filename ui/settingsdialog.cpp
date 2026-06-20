#include "settingsdialog.h"

#include <QVBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QDialogButtonBox>

SettingsDialog::SettingsDialog(const QString& currentHost, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("Settings");
    setMinimumWidth(380);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel("Ollama Host URL:"));

    m_hostEdit = new QLineEdit(currentHost);
    m_hostEdit->setPlaceholderText("http://127.0.0.1:11434");
    layout->addWidget(m_hostEdit);

    auto* buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

QString SettingsDialog::host() const {
    return m_hostEdit->text().trimmed();
}
