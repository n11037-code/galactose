#include "mainwindow.h"
#include "ollamaclient.h"
#include "store.h"
#include "sidebar.h"
#include "chatview.h"
#include "inputbar.h"
#include "settingsdialog.h"
#include "infopanel.h"

#include <QApplication>
#include <QSplitter>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QComboBox>
#include <QToolButton>
#include <QLabel>
#include <QSettings>
#include <QDialog>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QTextEdit>
#include <QFormLayout>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QUrl>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QJsonArray>

// ---------------------------------------------------------------------------
// Model config dialog — lightweight, defined locally
// ---------------------------------------------------------------------------
class ModelConfigDialog : public QDialog {
    Q_OBJECT
public:
    ModelConfigDialog(double temp, int numCtx, double topP,
                      const QString& systemPrompt, QWidget* parent = nullptr)
        : QDialog(parent) {
        setWindowTitle("Model Configuration");
        setMinimumWidth(360);

        auto* form = new QFormLayout(this);

        m_tempBox = new QDoubleSpinBox();
        m_tempBox->setRange(0.0, 2.0);
        m_tempBox->setSingleStep(0.1);
        m_tempBox->setDecimals(2);
        m_tempBox->setValue(temp);
        form->addRow("Temperature:", m_tempBox);

        m_ctxBox = new QSpinBox();
        m_ctxBox->setRange(512, 131072);
        m_ctxBox->setSingleStep(512);
        m_ctxBox->setValue(numCtx);
        form->addRow("Context size (num_ctx):", m_ctxBox);

        m_topPBox = new QDoubleSpinBox();
        m_topPBox->setRange(0.0, 1.0);
        m_topPBox->setSingleStep(0.05);
        m_topPBox->setDecimals(2);
        m_topPBox->setValue(topP);
        form->addRow("Top-p:", m_topPBox);

        m_sysPromptEdit = new QTextEdit();
        m_sysPromptEdit->setPlainText(systemPrompt);
        m_sysPromptEdit->setFixedHeight(100);
        m_sysPromptEdit->setPlaceholderText("Optional system prompt…");
        form->addRow("System prompt:", m_sysPromptEdit);

        auto* buttons =
            new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        form->addRow(buttons);
    }

    double  temperature()  const { return m_tempBox->value(); }
    int     numCtx()       const { return m_ctxBox->value(); }
    double  topP()         const { return m_topPBox->value(); }
    QString systemPrompt() const { return m_sysPromptEdit->toPlainText(); }

private:
    QDoubleSpinBox* m_tempBox;
    QSpinBox*       m_ctxBox;
    QDoubleSpinBox* m_topPBox;
    QTextEdit*      m_sysPromptEdit;
};

// moc needs to see Q_OBJECT inside the same translation unit
#include "mainwindow.moc"

// ---------------------------------------------------------------------------
// MainWindow
// ---------------------------------------------------------------------------
MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("Galactose Wrapper");
    resize(1100, 720);
    setAcceptDrops(true);

    // Persistence + networking
    QSettings appSettings;
    const QString savedHost =
        appSettings.value("host", "http://127.0.0.1:11434").toString();

    m_client = new OllamaClient(savedHost, this);
    m_store  = new Store(this);
    m_store->open();

    // ---- Sidebar -----------------------------------------------------------
    m_sidebar = new Sidebar();

    // ---- Main area (right of splitter) ------------------------------------
    m_mainArea   = new QWidget();
    auto* mainLay = new QVBoxLayout(m_mainArea);
    mainLay->setContentsMargins(0, 0, 0, 0);
    mainLay->setSpacing(0);

    // Top bar
    auto* topBar = new QHBoxLayout();
    topBar->setContentsMargins(8, 6, 8, 6);
    topBar->setSpacing(8);

    m_sidebarToggleBtn = new QToolButton();
    m_sidebarToggleBtn->setText("☰");   // ☰
    m_sidebarToggleBtn->setToolTip("Toggle sidebar");
    topBar->addWidget(m_sidebarToggleBtn);

    m_modelBox = new QComboBox();
    m_modelBox->setMinimumWidth(180);
    m_modelBox->setToolTip("Select model");
    topBar->addWidget(m_modelBox);

    m_statsLabel = new QLabel("Session: \xe2\x80\x94");  // em dash
    m_statsLabel->setMinimumWidth(260);
    topBar->addWidget(m_statsLabel);

    topBar->addStretch();

    auto* configBtn = new QToolButton();
    configBtn->setText("Config \xe2\x96\xbe");  // ▾
    configBtn->setToolTip("Model configuration (temperature, context, top-p, system prompt)");
    topBar->addWidget(configBtn);

    auto* settingsBtn = new QToolButton();
    settingsBtn->setText("\xe2\x9a\x99");  // ⚙
    settingsBtn->setToolTip("Settings (Ollama host)");
    topBar->addWidget(settingsBtn);

    m_infoPanelBtn = new QToolButton();
    m_infoPanelBtn->setText("\xe2\x98\xb0");  // ☰
    m_infoPanelBtn->setToolTip("Hardware info");
    topBar->addWidget(m_infoPanelBtn);

    mainLay->addLayout(topBar);

    // Chat transcript
    m_chatView = new ChatView();
    mainLay->addWidget(m_chatView, 1);

    // Input bar
    m_inputBar = new InputBar();
    mainLay->addWidget(m_inputBar);

    // ---- Drag overlay (child of mainArea, covers it during file drag) ------
    m_dragOverlay = new QLabel("Drop files here to attach", m_mainArea);
    static_cast<QLabel*>(m_dragOverlay)->setAlignment(Qt::AlignCenter);
    m_dragOverlay->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_dragOverlay->setStyleSheet(
        "background: #E3F2FD;"
        "border: 3px dashed #1565C0;"
        "color: #1565C0;"
        "font-size: 16px;");
    m_dragOverlay->hide();

    // ---- Info panel (right) ------------------------------------------------
    m_infoPanel = new InfoPanel();

    // ---- Splitter ----------------------------------------------------------
    m_splitter = new QSplitter(Qt::Horizontal);
    m_splitter->addWidget(m_sidebar);
    m_splitter->addWidget(m_mainArea);
    m_splitter->addWidget(m_infoPanel);
    m_splitter->setSizes({220, 880, 0});   // info panel hidden initially
    m_splitter->setChildrenCollapsible(true);

    setCentralWidget(m_splitter);

    // ---- Signal wiring -----------------------------------------------------
    connect(m_sidebarToggleBtn, &QToolButton::clicked, this, [this]() {
        const QList<int> sz = m_splitter->sizes();
        if (sz.at(0) > 0)
            m_splitter->setSizes({0, sz[1] + sz[0], sz[2]});
        else
            m_splitter->setSizes({220, sz[1] - 220, sz[2]});
    });

    connect(m_infoPanelBtn, &QToolButton::clicked, this, [this]() {
        const QList<int> sz = m_splitter->sizes();
        if (sz.at(2) > 0)
            m_splitter->setSizes({sz[0], sz[1] + sz[2], 0});
        else
            m_splitter->setSizes({sz[0], sz[1] - 260, 260});
    });

    connect(m_sidebar, &Sidebar::newChatRequested,
            this, &MainWindow::startNewChat);
    connect(m_sidebar, &Sidebar::conversationSelected,
            this, &MainWindow::loadConversation);
    connect(m_sidebar, &Sidebar::conversationDeleteRequested,
            this, &MainWindow::deleteConversation);
    connect(m_sidebar, &Sidebar::assignConversation,
            this, &MainWindow::assignConversation);
    connect(m_sidebar, &Sidebar::createProjectForConversation,
            this, &MainWindow::createProjectForConversation);
    connect(m_sidebar, &Sidebar::newProjectRequested,
            this, &MainWindow::newProject);
    connect(m_sidebar, &Sidebar::projectDeleteRequested,
            this, &MainWindow::deleteProject);
    connect(m_inputBar, &InputBar::sendRequested,
            this, &MainWindow::onSend);
    connect(m_inputBar, &InputBar::interruptRequested,
            this, [this]() { if (m_streaming) m_client->cancel(); });
    connect(configBtn,   &QToolButton::clicked,
            this, &MainWindow::openModelConfig);
    connect(settingsBtn, &QToolButton::clicked,
            this, &MainWindow::openSettings);

    connect(m_client, &OllamaClient::modelsReady,
            this, &MainWindow::onModels);
    connect(m_client, &OllamaClient::tokenReceived,
            this, &MainWindow::onToken);
    connect(m_client, &OllamaClient::responseComplete,
            this, &MainWindow::onComplete);
    connect(m_client, &OllamaClient::errorOccurred,
            this, &MainWindow::onError);
    connect(m_client, &OllamaClient::statsReceived,
            this, &MainWindow::onStats);

    // ---- Initial data load -------------------------------------------------
    reloadSidebar();
    m_fetchingModels = true;
    m_sidebar->setConnectionState(Sidebar::ConnState::Connecting);
    m_client->listModels();
}

// ---------------------------------------------------------------------------
// Drag and drop
// ---------------------------------------------------------------------------
void MainWindow::dragEnterEvent(QDragEnterEvent* ev) {
    if (ev->mimeData()->hasUrls()) {
        ev->acceptProposedAction();
        m_dragOverlay->setGeometry(m_mainArea->rect());
        m_dragOverlay->show();
        m_dragOverlay->raise();
    }
}

void MainWindow::dragLeaveEvent(QDragLeaveEvent* ev) {
    Q_UNUSED(ev)
    m_dragOverlay->hide();
}

void MainWindow::dropEvent(QDropEvent* ev) {
    m_dragOverlay->hide();
    for (const QUrl& url : ev->mimeData()->urls()) {
        if (url.isLocalFile())
            m_inputBar->addAttachment(url.toLocalFile());
    }
    ev->acceptProposedAction();
}

// ---------------------------------------------------------------------------
// Chat lifecycle
// ---------------------------------------------------------------------------
void MainWindow::startNewChat() {
    if (m_streaming)
        m_client->cancel();

    m_currentConvId       = 0;
    m_history             = QJsonArray();
    m_assistantBuf.clear();
    m_streaming           = false;
    m_temperature         = 0.7;
    m_numCtx              = 4096;
    m_topP                = 0.9;
    m_systemPrompt.clear();
    m_sessionPromptTokens = 0;
    m_sessionEvalTokens   = 0;
    m_lastTokPerSec       = 0.0;

    m_chatView->clear();
    m_inputBar->setSendEnabled(true);
    m_statsLabel->setText("Session: \xe2\x80\x94");
}

void MainWindow::loadConversation(int id) {
    if (m_streaming)
        m_client->cancel();

    m_currentConvId = id;
    const ConvRecord conv = m_store->getConversation(id);

    // Restore per-conversation model config
    m_temperature  = conv.settings.value("temperature").toDouble(0.7);
    m_numCtx       = conv.settings.value("num_ctx").toInt(4096);
    m_topP         = conv.settings.value("top_p").toDouble(0.9);
    m_systemPrompt = conv.settings.value("system_prompt").toString();

    // Restore model selection
    const int idx = m_modelBox->findText(conv.model);
    if (idx >= 0)
        m_modelBox->setCurrentIndex(idx);

    // Rebuild history and transcript
    const QList<MsgRecord> msgs = m_store->getMessages(id);
    m_history = QJsonArray();
    for (const auto& msg : msgs)
        m_history.append(QJsonObject{{"role", msg.role}, {"content", msg.content}});

    m_chatView->loadMessages(msgs, conv.model);

    m_assistantBuf.clear();
    m_streaming           = false;
    m_sessionPromptTokens = 0;
    m_sessionEvalTokens   = 0;
    m_lastTokPerSec       = 0.0;
    m_inputBar->setSendEnabled(true);
    m_statsLabel->setText("Session: \xe2\x80\x94");
}

void MainWindow::deleteConversation(int id) {
    const ConvRecord conv = m_store->getConversation(id);
    const QString title = conv.title.isEmpty() ? "(untitled)" : conv.title;
    const auto answer = QMessageBox::question(
        this, "Delete chat",
        "Delete \"" + title + "\"? This cannot be undone.",
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    // If the conversation being streamed right now is deleted, stop it.
    if (m_streaming && id == m_currentConvId)
        m_client->cancel();

    m_store->deleteConversation(id);
    reloadSidebar();

    // If the open conversation was deleted, reset to a fresh chat.
    if (id == m_currentConvId)
        startNewChat();
}

void MainWindow::reloadSidebar() {
    m_sidebar->reload(m_store->listProjects(), m_store->listConversations());
}

void MainWindow::assignConversation(int convId, int projectId) {
    m_store->setConversationProject(convId, projectId);
    reloadSidebar();
}

void MainWindow::createProjectForConversation(int convId, const QString& name) {
    const int pid = m_store->createProject(name);
    m_store->setConversationProject(convId, pid);
    reloadSidebar();
}

void MainWindow::newProject(const QString& name) {
    m_store->createProject(name);
    reloadSidebar();
}

void MainWindow::deleteProject(int id) {
    const auto projects = m_store->listProjects();
    QString name;
    for (const auto& p : projects)
        if (p.id == id) { name = p.name; break; }

    const auto answer = QMessageBox::question(
        this, "Delete project",
        "Delete project \"" + name + "\"? Its chats will be moved back to history.",
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    m_store->deleteProject(id);
    reloadSidebar();
}

void MainWindow::onSend(const QString& text, const QList<AttachedFile>& files) {
    if (m_streaming)
        return;

    const QString model = m_modelBox->currentText();
    if (model.isEmpty()) {
        m_chatView->appendError(
            "No model selected. Is Ollama running? Try: ollama pull llama3.2");
        return;
    }

    // Build outgoing message — inject file contents
    QString outgoing = text;
    QStringList attachedNames;
    for (const auto& f : files) {
        QFile file(f.path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            m_chatView->appendError("Could not read: " + f.name);
            continue;
        }
        static constexpr qint64 kMaxBytes = 128 * 1024;
        QByteArray bytes = file.read(kMaxBytes + 1);
        const bool truncated = (bytes.size() > kMaxBytes);
        if (truncated)
            bytes.truncate(kMaxBytes);

        const QString fileText = QString::fromUtf8(bytes);
        outgoing = "--- file: " + f.name + " ---\n" +
                   fileText + (truncated ? "\n[truncated at 128 KB]" : "") +
                   "\n--- end file: " + f.name + " ---\n\n" + outgoing;
        attachedNames << f.name;
    }

    // Warn if attached content likely exceeds the context window
    if (!attachedNames.isEmpty()) {
        const int estTokens = outgoing.length() / 4;  // ~4 chars per token
        if (estTokens > m_numCtx) {
            const auto answer = QMessageBox::warning(
                this, "Context budget exceeded",
                QString("The message including attached files is approximately %1 tokens, "
                        "but the context window (num_ctx) is set to %2 tokens.\n\n"
                        "Ollama will silently truncate older context. Send anyway?")
                    .arg(estTokens).arg(m_numCtx),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer != QMessageBox::Yes)
                return;
        }
    }

    // Create conversation row on first message
    if (m_currentConvId == 0) {
        const QString title = text.left(60).simplified();
        m_currentConvId = m_store->createConversation(title, model, currentSettings());
        reloadSidebar();
    } else {
        // Keep model up-to-date if changed
        m_store->updateConversationModel(m_currentConvId, model);
    }

    // Persist and accumulate history
    m_store->addMessage(m_currentConvId, "user", outgoing);
    m_history.append(QJsonObject{{"role", "user"}, {"content", outgoing}});

    // Show in transcript (display text, not the injected version)
    QString displayText = text;
    if (!attachedNames.isEmpty())
        displayText += "\n[attached: " + attachedNames.join(", ") + "]";
    m_chatView->appendUserMessage(displayText);
    m_chatView->beginAssistantMessage(model);

    m_assistantBuf.clear();
    m_streaming = true;
    m_inputBar->setSendEnabled(false);

    // Prepend system prompt for the API call (not stored as a DB message)
    QJsonArray apiMessages;
    if (!m_systemPrompt.trimmed().isEmpty())
        apiMessages.append(
            QJsonObject{{"role", "system"}, {"content", m_systemPrompt}});
    for (const auto& v : m_history)
        apiMessages.append(v);

    m_client->sendChat(model, apiMessages, m_temperature, m_numCtx, m_topP);
}

void MainWindow::onToken(const QString& token) {
    m_assistantBuf += token;
    m_chatView->appendAssistantToken(token);
}

void MainWindow::onComplete() {
    if (!m_assistantBuf.isEmpty()) {
        m_history.append(
            QJsonObject{{"role", "assistant"}, {"content", m_assistantBuf}});
        if (m_currentConvId > 0)
            m_store->addMessage(m_currentConvId, "assistant", m_assistantBuf);
    }
    m_chatView->endAssistantMessage();
    m_streaming = false;
    m_inputBar->setSendEnabled(true);
    m_assistantBuf.clear();
}

void MainWindow::onModels(const QStringList& models) {
    m_fetchingModels = false;
    m_connected      = true;
    m_sidebar->setConnectionState(Sidebar::ConnState::Connected);

    const QString prev = m_modelBox->currentText();
    m_modelBox->clear();
    m_modelBox->addItems(models);

    if (models.isEmpty()) {
        m_chatView->appendError(
            "No models found. Is Ollama running? Try: ollama pull llama3.2");
    } else if (!prev.isEmpty()) {
        const int i = m_modelBox->findText(prev);
        if (i >= 0)
            m_modelBox->setCurrentIndex(i);
    }
}

void MainWindow::onError(const QString& message) {
    if (m_fetchingModels) {
        m_fetchingModels = false;
        m_connected      = false;
        m_sidebar->setConnectionState(Sidebar::ConnState::Disconnected);
        m_chatView->appendError(
            "Cannot reach Ollama: " + message +
            "\nMake sure Ollama is running (ollama serve).");
    } else {
        // Chat error — may be 429/503 (server busy): re-enable send
        m_chatView->appendError(message);
    }

    if (m_streaming) {
        m_chatView->endAssistantMessage();
        m_streaming = false;
        m_inputBar->setSendEnabled(true);
    }
}

void MainWindow::onStats(int promptTokens, int evalTokens, qint64 evalDurationNs) {
    m_sessionPromptTokens += promptTokens;
    m_sessionEvalTokens   += evalTokens;
    m_lastTokPerSec = (evalDurationNs > 0)
        ? evalTokens / (evalDurationNs / 1e9)
        : 0.0;
    updateStatsLabel();
}

// ---------------------------------------------------------------------------
// Settings / config dialogs
// ---------------------------------------------------------------------------
void MainWindow::openSettings() {
    SettingsDialog dlg(m_client->host(), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QString newHost = dlg.host();
    if (newHost.isEmpty() || newHost == m_client->host())
        return;
    m_client->setHost(newHost);
    QSettings().setValue("host", newHost);
    m_fetchingModels = true;
    m_sidebar->setConnectionState(Sidebar::ConnState::Connecting);
    m_client->listModels();
}

void MainWindow::openModelConfig() {
    ModelConfigDialog dlg(m_temperature, m_numCtx, m_topP, m_systemPrompt, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    m_temperature  = dlg.temperature();
    m_numCtx       = dlg.numCtx();
    m_topP         = dlg.topP();
    m_systemPrompt = dlg.systemPrompt();
    if (m_currentConvId > 0)
        saveCurrentConvSettings();
}

void MainWindow::saveCurrentConvSettings() {
    m_store->updateConversationSettings(m_currentConvId, currentSettings());
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
QJsonObject MainWindow::currentSettings() const {
    QJsonObject s;
    s["temperature"]  = m_temperature;
    s["num_ctx"]      = m_numCtx;
    s["top_p"]        = m_topP;
    s["system_prompt"] = m_systemPrompt;
    return s;
}

QString MainWindow::formatTokenCount(int n) const {
    if (n < 1000)
        return QString::number(n);
    if (n < 1'000'000)
        return QString::number(n / 1000.0, 'f', 1) + "k";
    return QString::number(n / 1'000'000.0, 'f', 2) + "m";
}

void MainWindow::updateStatsLabel() {
    m_statsLabel->setText(
        QString("Session: %1 in / %2 out \xc2\xb7 %3 tok/s")
            .arg(formatTokenCount(m_sessionPromptTokens))
            .arg(formatTokenCount(m_sessionEvalTokens))
            .arg(m_lastTokPerSec, 0, 'f', 1));
}
