#include "inputbar.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextEdit>
#include <QTextDocument>
#include <QPushButton>
#include <QLabel>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeyEvent>
#include <QEvent>

InputBar::InputBar(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 4, 6, 6);
    root->setSpacing(4);

    // Chips row — hidden until files are attached
    m_chipsWidget  = new QWidget();
    m_chipsLayout  = new QHBoxLayout(m_chipsWidget);
    m_chipsLayout->setContentsMargins(0, 0, 0, 0);
    m_chipsLayout->setSpacing(6);
    m_chipsLayout->addStretch();
    m_chipsWidget->hide();
    root->addWidget(m_chipsWidget);

    // Input row: text field + big square ENTER button
    auto* row = new QHBoxLayout();
    row->setSpacing(6);

    m_input = new QTextEdit();
    m_input->setPlaceholderText("Type a message… (Enter to send, Shift+Enter for newline)");
    m_input->setFixedHeight(72);   // matches the ENTER button's resting height
    m_input->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_input->installEventFilter(this);
    row->addWidget(m_input, 1);

    auto* btnCol = new QVBoxLayout();
    btnCol->setSpacing(4);

    m_sendBtn = new QPushButton("ENTER");
    m_sendBtn->setFixedSize(80, 46);
    btnCol->addWidget(m_sendBtn);

    m_interruptBtn = new QPushButton("\xe2\x96\xa0 Stop");  // ■ Stop
    m_interruptBtn->setFixedSize(80, 22);
    m_interruptBtn->setEnabled(false);
    m_interruptBtn->setToolTip("Interrupt the current response");
    btnCol->addWidget(m_interruptBtn);

    row->addLayout(btnCol);

    root->addLayout(row);

    // Bottom row: attach (+) sits below the text input, left-aligned
    auto* bottomRow = new QHBoxLayout();
    bottomRow->setContentsMargins(0, 0, 0, 0);
    m_attachBtn = new QPushButton("+");
    m_attachBtn->setFixedWidth(34);
    m_attachBtn->setToolTip("Attach text file");
    bottomRow->addWidget(m_attachBtn);
    bottomRow->addStretch();
    root->addLayout(bottomRow);

    connect(m_attachBtn,    &QPushButton::clicked, this, &InputBar::onAttach);
    connect(m_sendBtn,      &QPushButton::clicked, this, &InputBar::onSend);
    connect(m_interruptBtn, &QPushButton::clicked, this, &InputBar::interruptRequested);
    connect(m_input->document(), &QTextDocument::contentsChanged,
            this, &InputBar::updateHeight);
}

bool InputBar::eventFilter(QObject* obj, QEvent* ev) {
    if (obj == m_input && ev->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(ev);
        const bool isReturn =
            ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter;
        if (isReturn && !(ke->modifiers() & Qt::ShiftModifier)) {
            if (m_sendBtn->isEnabled())
                onSend();
            return true;
        }
    }
    return QWidget::eventFilter(obj, ev);
}

void InputBar::updateHeight() {
    const int margins = 12;
    const int lineH   = m_input->fontMetrics().lineSpacing();
    const int docH    = static_cast<int>(m_input->document()->size().height());
    const int minH    = 72;  // resting height, matches the ENTER button
    const int maxH    = lineH * 8 + margins;
    m_input->setFixedHeight(qBound(minH, docH + margins, maxH));
}

void InputBar::setSendEnabled(bool enabled) {
    m_sendBtn->setEnabled(enabled);
    m_attachBtn->setEnabled(enabled);
    m_interruptBtn->setEnabled(!enabled);
}

void InputBar::addAttachment(const QString& filePath) {
    const QFileInfo fi(filePath);
    if (!fi.exists())
        return;
    for (const auto& f : m_files)
        if (f.path == filePath)
            return;
    m_files.push_back({fi.fileName(), filePath, fi.size()});
    rebuildChips();
}

void InputBar::removeAttachment(const QString& path) {
    m_files.removeIf([&path](const AttachedFile& f) { return f.path == path; });
    rebuildChips();
}

void InputBar::rebuildChips() {
    // Remove all chip widgets (keep the trailing stretch at count()-1)
    while (m_chipsLayout->count() > 1) {
        QLayoutItem* item = m_chipsLayout->takeAt(0);
        if (item->widget())
            item->widget()->deleteLater();
        delete item;
    }

    for (const auto& f : m_files) {
        auto* chip       = new QWidget();
        auto* chipLayout = new QHBoxLayout(chip);
        chipLayout->setContentsMargins(6, 2, 4, 2);
        chipLayout->setSpacing(4);
        chipLayout->addWidget(new QLabel(f.name));

        auto* closeBtn = new QPushButton("\xc3\x97");  // UTF-8 × (U+00D7)
        closeBtn->setFixedSize(18, 18);
        closeBtn->setFlat(true);
        const QString p = f.path;
        connect(closeBtn, &QPushButton::clicked,
                this, [this, p]() { removeAttachment(p); });
        chipLayout->addWidget(closeBtn);

        m_chipsLayout->insertWidget(m_chipsLayout->count() - 1, chip);
    }

    m_chipsWidget->setVisible(!m_files.isEmpty());
}

void InputBar::onAttach() {
    const QString path = QFileDialog::getOpenFileName(
        this, "Attach text file", {},
        "Text files (*.txt *.md *.json *.csv *.cpp *.h *.py *.js *.ts *.log);;"
        "All files (*)");
    if (!path.isEmpty())
        addAttachment(path);
}

void InputBar::onSend() {
    const QString text = m_input->toPlainText().trimmed();
    if (text.isEmpty() && m_files.isEmpty())
        return;

    const QList<AttachedFile> files = m_files;
    m_input->clear();
    m_files.clear();
    rebuildChips();
    emit sendRequested(text, files);
}
