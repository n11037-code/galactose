#include "sidebar.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QListWidget>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QLabel>
#include <QMenu>
#include <QInputDialog>

// Roles for stashing ids on items
static constexpr int kConvIdRole = Qt::UserRole;       // chat rows
static constexpr int kProjIdRole = Qt::UserRole + 1;   // project header rows

Sidebar::Sidebar(QWidget* parent) : QWidget(parent) {
    setMinimumWidth(160);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(4);

    auto* newChatBtn = new QPushButton("+ New Chat");
    layout->addWidget(newChatBtn);

    auto* histHeader = new QLabel("CHAT HISTORY");
    histHeader->setAlignment(Qt::AlignCenter);
    layout->addWidget(histHeader);

    m_historyList = new QListWidget();
    m_historyList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_historyList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(m_historyList, 1);

    auto* projectsHeader = new QLabel("PROJECTS");
    projectsHeader->setAlignment(Qt::AlignCenter);
    projectsHeader->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    layout->addWidget(projectsHeader);

    m_projectsTree = new QTreeWidget();
    m_projectsTree->setHeaderHidden(true);
    m_projectsTree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_projectsTree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_projectsTree->setIndentation(12);
    // Sized to its content so it doesn't steal the history list's space.
    m_projectsTree->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    m_projectsTree->setMaximumHeight(220);
    layout->addWidget(m_projectsTree);

    auto* newProjectBtn = new QPushButton("+ New project");
    newProjectBtn->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    layout->addWidget(newProjectBtn);

    auto* bottomRow = new QHBoxLayout();
    m_statusLabel = new QLabel();
    bottomRow->addWidget(m_statusLabel);
    bottomRow->addStretch();
    layout->addLayout(bottomRow);

    setConnectionState(ConnState::Disconnected);

    connect(newChatBtn, &QPushButton::clicked,
            this, &Sidebar::newChatRequested);

    connect(newProjectBtn, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        const QString name = QInputDialog::getText(
            this, "New project", "Project name:", QLineEdit::Normal, {}, &ok);
        if (ok && !name.trimmed().isEmpty())
            emit newProjectRequested(name.trimmed());
    });

    // Clicking a chat in the history list — clear any tree selection.
    connect(m_historyList, &QListWidget::itemClicked,
            this, [this](QListWidgetItem* item) {
        m_projectsTree->clearSelection();
        emit conversationSelected(item->data(kConvIdRole).toInt());
    });

    // Clicking a chat under a project — clear history selection. Project
    // header rows carry no conv id, so ignore those.
    connect(m_projectsTree, &QTreeWidget::itemClicked,
            this, [this](QTreeWidgetItem* item, int) {
        const int convId = item->data(0, kConvIdRole).toInt();
        if (convId > 0) {
            m_historyList->clearSelection();
            emit conversationSelected(convId);
        }
    });
}

QWidget* Sidebar::makeChatRow(int convId, const QString& title, int currentProjectId) {
    auto* row    = new QWidget();
    auto* rowLay = new QHBoxLayout(row);
    rowLay->setContentsMargins(4, 2, 2, 2);
    rowLay->setSpacing(4);

    auto* titleLabel = new QLabel(title.isEmpty() ? "(untitled)" : title);
    titleLabel->setToolTip(title);
    titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    titleLabel->setMinimumWidth(0);
    rowLay->addWidget(titleLabel, 1);

    // Add-to-project (+) button — opens a menu of projects / new project.
    auto* addBtn = new QPushButton("+");
    addBtn->setFixedSize(18, 18);
    addBtn->setFlat(true);
    addBtn->setToolTip("Add to project");
    addBtn->setCursor(Qt::PointingHandCursor);
    connect(addBtn, &QPushButton::clicked, this, [this, convId, currentProjectId, addBtn]() {
        QMenu menu;
        for (const auto& p : m_projects) {
            QAction* act = menu.addAction(p.name);
            act->setCheckable(true);
            act->setChecked(p.id == currentProjectId);
            const int pid = p.id;
            connect(act, &QAction::triggered, this, [this, convId, pid]() {
                emit assignConversation(convId, pid);
            });
        }
        if (!m_projects.isEmpty())
            menu.addSeparator();
        connect(menu.addAction("New project…"), &QAction::triggered,
                this, [this, convId]() {
            bool ok = false;
            const QString name = QInputDialog::getText(
                this, "New project", "Project name:", QLineEdit::Normal, {}, &ok);
            if (ok && !name.trimmed().isEmpty())
                emit createProjectForConversation(convId, name.trimmed());
        });
        if (currentProjectId != 0) {
            menu.addSeparator();
            connect(menu.addAction("Remove from project"), &QAction::triggered,
                    this, [this, convId]() { emit assignConversation(convId, 0); });
        }
        menu.exec(addBtn->mapToGlobal(addBtn->rect().bottomLeft()));
    });
    rowLay->addWidget(addBtn);

    // Delete (×) button
    auto* delBtn = new QPushButton("\xc3\x97");  // ×
    delBtn->setFixedSize(18, 18);
    delBtn->setFlat(true);
    delBtn->setToolTip("Delete chat");
    delBtn->setCursor(Qt::PointingHandCursor);
    connect(delBtn, &QPushButton::clicked, this, [this, convId]() {
        emit conversationDeleteRequested(convId);
    });
    rowLay->addWidget(delBtn);

    return row;
}

QWidget* Sidebar::makeProjectRow(int projId, const QString& name, int count) {
    auto* row    = new QWidget();
    auto* rowLay = new QHBoxLayout(row);
    rowLay->setContentsMargins(4, 2, 2, 2);
    rowLay->setSpacing(4);

    auto* titleLabel = new QLabel(QString("%1 (%2)").arg(name).arg(count));
    titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    titleLabel->setMinimumWidth(0);
    QFont f = titleLabel->font();
    f.setBold(true);
    titleLabel->setFont(f);
    rowLay->addWidget(titleLabel, 1);

    auto* delBtn = new QPushButton("\xc3\x97");  // ×
    delBtn->setFixedSize(18, 18);
    delBtn->setFlat(true);
    delBtn->setToolTip("Delete project");
    delBtn->setCursor(Qt::PointingHandCursor);
    connect(delBtn, &QPushButton::clicked, this, [this, projId]() {
        emit projectDeleteRequested(projId);
    });
    rowLay->addWidget(delBtn);

    return row;
}

void Sidebar::reload(const QList<ProjectRecord>& projects,
                     const QList<ConvRecord>& convs) {
    m_projects = projects;

    m_historyList->clear();
    m_projectsTree->clear();

    // Unassigned chats -> CHAT HISTORY (convs arrive newest-first from DB)
    for (const auto& c : convs) {
        if (c.projectId != 0)
            continue;
        auto* item = new QListWidgetItem();
        item->setData(kConvIdRole, c.id);
        auto* row = makeChatRow(c.id, c.title, 0);
        item->setSizeHint(QSize(0, row->sizeHint().height()));
        m_historyList->addItem(item);
        m_historyList->setItemWidget(item, row);
    }

    // Projects -> tree, each with its chats nested underneath
    for (const auto& p : projects) {
        int count = 0;
        QList<ConvRecord> members;
        for (const auto& c : convs)
            if (c.projectId == p.id) {
                members << c;
                ++count;
            }

        auto* header = new QTreeWidgetItem(m_projectsTree);
        header->setData(0, kProjIdRole, p.id);
        header->setFlags(header->flags() & ~Qt::ItemIsSelectable);
        auto* headerRow = makeProjectRow(p.id, p.name, count);
        header->setSizeHint(0, QSize(0, headerRow->sizeHint().height()));
        m_projectsTree->setItemWidget(header, 0, headerRow);

        for (const auto& c : members) {
            auto* child = new QTreeWidgetItem(header);
            child->setData(0, kConvIdRole, c.id);
            auto* row = makeChatRow(c.id, c.title, p.id);
            child->setSizeHint(0, QSize(0, row->sizeHint().height()));
            m_projectsTree->setItemWidget(child, 0, row);
        }
        header->setExpanded(true);
    }
}

void Sidebar::setConnectionState(ConnState state) {
    // Inline HTML colours the dot — no stylesheet/QSS file required.
    QString color, text;
    switch (state) {
    case ConnState::Connected:
        color = "#2ecc71"; text = "Connected";    break;  // green
    case ConnState::Connecting:
        color = "#e67e22"; text = "Connecting…";  break;  // orange
    case ConnState::Disconnected:
        color = "#e74c3c"; text = "Disconnected";  break;  // red
    }
    m_statusLabel->setText(
        QString("<span style='color:%1;'>\xe2\x97\x8f</span> %2").arg(color, text));
}
