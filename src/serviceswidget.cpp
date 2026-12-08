/*
 * Tux Manager - Linux system monitor
 * Copyright (C) 2026 Petr Bena <petr@bena.rocks>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "serviceswidget.h"
#include "ui_serviceswidget.h"

#include "os/servicehelper.h"
#include "configuration.h"
#include "ui/uihelper.h"
#include "win7/win7views.h"

#include <QClipboard>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QGuiApplication>
#include <QPushButton>
#include <QMenu>
#include <QMetaObject>
#include <QMessageBox>

#include <algorithm>

void ServiceRefreshWorker::fetch(quint64 token)
{
    QString reason;
    const bool systemdAvailable = OS::ServiceHelper::IsSystemdAvailable(&reason);
    QString error;
    QList<OS::Service> services;
    if (systemdAvailable)
        services = OS::Service::LoadAll(&error);

    emit fetched(token, systemdAvailable, reason, services, error);
}

ServicesWidget::ServicesWidget(QWidget *parent, bool detailed)
    : QWidget(parent)
    , ui(new Ui::ServicesWidget)
    , m_model(new OS::ServiceModel(this))
    , m_proxy(new OS::ServiceFilterProxy(this))
    , m_refreshTimer(new QTimer(this))
    , m_workerThread(new QThread(this))
    , m_worker(new ServiceRefreshWorker())
    , m_detailed(detailed)
{
    this->ui->setupUi(this);

    if (!detailed)
    {
        // Windows 7: no search box or counter, a "Services..." button bottom
        // right with the administrator shield
        Win7::HeaderView::Install(this->ui->tableView);
        this->ui->searchLabel->hide();
        this->ui->searchEdit->hide();
        this->ui->statusLabel->hide();
        for (int i = 0; i < this->ui->toolbarLayout->count(); ++i)
            if (QSpacerItem *spacer = this->ui->toolbarLayout->itemAt(i)->spacerItem())
                spacer->changeSize(0, 0, QSizePolicy::Fixed, QSizePolicy::Fixed);
        this->ui->toolbarLayout->setSpacing(0);
        Win7::SetPageMargins(this->ui->verticalLayout, this);
        this->ui->tableView->setAlternatingRowColors(false);
        this->ui->tableView->setWordWrap(false);
        this->ui->tableView->setTabKeyNavigation(false);
        this->ui->tableView->verticalHeader()->setDefaultSectionSize(this->fontMetrics().height() + 2);
        this->m_buttonRow = new QWidget(this);
        auto *buttons = new QHBoxLayout(this->m_buttonRow);
        Win7::SetButtonRowSpacing(buttons, this);
        buttons->setContentsMargins(0, 0, 0, 0);
        buttons->addStretch(1);
        auto *servicesButton = new Win7::ShieldButton(tr("&Services..."), this->m_buttonRow);
        buttons->addWidget(servicesButton);
        this->ui->verticalLayout->addWidget(this->m_buttonRow);
        connect(servicesButton, &QPushButton::clicked, this, &ServicesWidget::servicesWindowRequested);
    }
    qRegisterMetaType<OS::Service>("Os::Service");
    qRegisterMetaType<QList<OS::Service>>("QList<Os::Service>");

    this->m_proxy->setSourceModel(this->m_model);
    connect(this->ui->searchEdit, &QLineEdit::textChanged, this->m_proxy, &OS::ServiceFilterProxy::setFilterFixedString);

    this->ui->tableView->setModel(this->m_proxy);
    this->ui->tableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    this->ui->tableView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    this->ui->tableView->setShowGrid(false);
    this->ui->tableView->setContextMenuPolicy(Qt::CustomContextMenu);
    this->ui->tableView->verticalHeader()->hide();

    QHeaderView *hv = this->ui->tableView->horizontalHeader();
    hv->setSectionsMovable(true);
    hv->setStretchLastSection(false);
    hv->setContextMenuPolicy(Qt::CustomContextMenu);
    for (int col = 0; col < OS::ServiceModel::ColCount; ++col)
        hv->setSectionResizeMode(col, QHeaderView::Interactive);
    hv->setMinimumSectionSize(30);
    connect(hv, &QHeaderView::sectionMoved, this, [this]() { this->saveHeaderState(); });
    connect(hv, &QHeaderView::sectionResized, this, [this]() { this->saveHeaderState(); });
    QTableView *tv = this->ui->tableView;
    tv->setColumnWidth(OS::ServiceModel::ColService, 120);
    tv->setColumnWidth(OS::ServiceModel::ColPid, 50);
    tv->setColumnWidth(OS::ServiceModel::ColDescription, 220);
    tv->setColumnWidth(OS::ServiceModel::ColActive, 70);
    tv->setColumnWidth(OS::ServiceModel::ColGroup, 110);
    tv->setColumnWidth(OS::ServiceModel::ColLoad, 80);
    tv->setColumnWidth(OS::ServiceModel::ColSubState, 80);
    if (!detailed)
    {
        hv->hideSection(OS::ServiceModel::ColLoad);
        hv->hideSection(OS::ServiceModel::ColSubState);
    } else
    {
        hv->setSectionResizeMode(OS::ServiceModel::ColDescription, QHeaderView::Stretch);
    }
    tv->setSortingEnabled(true);
    tv->sortByColumn(OS::ServiceModel::ColService, Qt::AscendingOrder);
    if (!detailed)
    {
        Win7::ShowColumnLines(tv, hv);
        // Windows 7: Name 80, PID 40, Description 80, Status 52, Group 80 px
        if (CFG->ServicesHeaderState.isEmpty() || !hv->restoreState(CFG->ServicesHeaderState))
            Win7::FitColumnsWhenShown(tv, hv, {
                { OS::ServiceModel::ColService, 80 }, { OS::ServiceModel::ColPid, 40 },
                { OS::ServiceModel::ColDescription, 80 }, { OS::ServiceModel::ColActive, 52 },
                { OS::ServiceModel::ColGroup, 80 } });
    }
    this->m_headerPersistenceEnabled = !detailed;

    connect(hv, &QHeaderView::customContextMenuRequested, this, &ServicesWidget::onHeaderContextMenu);
    connect(this->ui->tableView, &QTableView::customContextMenuRequested, this, &ServicesWidget::onTableContextMenu);
    connect(this->ui->tableView->selectionModel(), &QItemSelectionModel::selectionChanged, this, &ServicesWidget::selectionChanged);
    Win7::OpenKeyboardMenusAtSelection(this->ui->tableView);
    connect(this->m_refreshTimer, &QTimer::timeout, this, &ServicesWidget::onTimerTick);

    this->m_worker->moveToThread(this->m_workerThread);
    connect(this->m_workerThread, &QThread::finished, this->m_worker, &QObject::deleteLater);
    connect(this, &ServicesWidget::requestRefresh, this->m_worker, &ServiceRefreshWorker::fetch, Qt::QueuedConnection);
    connect(this->m_worker, &ServiceRefreshWorker::fetched, this, &ServicesWidget::onRefreshFinished, Qt::QueuedConnection);
    this->m_workerThread->start();
}

ServicesWidget::~ServicesWidget()
{
    this->m_refreshTimer->stop();
    this->m_workerThread->quit();
    this->m_workerThread->wait(1000);
    delete this->ui;
}

void ServicesWidget::SetActive(bool active)
{
    if (this->m_active == active)
        return;

    this->m_active = active;
    if (active)
    {
        this->startRefresh();
        this->m_refreshTimer->start(CFG->RefreshRateMs);
    } else
    {
        this->m_refreshTimer->stop();
        this->m_refreshPending = false;
    }
}

void ServicesWidget::onTimerTick()
{
    if (CFG->RefreshPaused)
        return;
    this->startRefresh();
}

void ServicesWidget::SelectService(const QString &name)
{
    this->m_pendingSelection = name.endsWith(QLatin1String(".service")) ? name : name + QStringLiteral(".service");
    this->selectPending();
}

bool ServicesWidget::selectPending()
{
    const QList<OS::Service> &services = this->m_model->services();
    for (int row = 0; row < services.size(); ++row)
    {
        if (services.at(row).Unit != this->m_pendingSelection)
            continue;
        const QModelIndex proxyIndex = this->m_proxy->mapFromSource(this->m_model->index(row, OS::ServiceModel::ColService));
        if (!proxyIndex.isValid())
            return false;
        this->ui->tableView->selectionModel()->select(proxyIndex, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        this->ui->tableView->setCurrentIndex(proxyIndex);
        this->ui->tableView->scrollTo(proxyIndex, QAbstractItemView::PositionAtCenter);
        this->ui->tableView->setFocus();
        this->m_pendingSelection.clear();
        return true;
    }
    return false;
}

void ServicesWidget::RefreshNow()
{
    const bool paused = CFG->RefreshPaused;
    CFG->RefreshPaused = false;
    this->startRefresh();
    CFG->RefreshPaused = paused;
}

void ServicesWidget::SetInterval(int ms)
{
    this->m_refreshTimer->setInterval(ms);
}

void ServicesWidget::startRefresh()
{
    if (CFG->RefreshPaused)
    {
        this->m_refreshPending = false;
        return;
    }

    if (this->m_tableContextMenuOpen)
    {
        this->m_refreshPending = true;
        return;
    }

    if (this->m_refreshInFlight)
    {
        this->m_refreshPending = true;
        return;
    }

    this->m_refreshInFlight = true;
    this->m_refreshPending = false;
    ++this->m_refreshToken;
    emit requestRefresh(this->m_refreshToken);
}

void ServicesWidget::onRefreshFinished(quint64 token, bool systemdAvailable, const QString &reason, const QList<OS::Service> &services, const QString &error)
{
    if (token != this->m_refreshToken)
        return;

    this->m_refreshInFlight = false;

    if (!this->m_active)
        return;

    if (this->m_tableContextMenuOpen)
    {
        this->m_refreshPending = true;
        return;
    }

    if (!systemdAvailable)
    {
        this->ui->tableView->setVisible(false);
        this->ui->unavailableLabel->setVisible(true);
        this->ui->unavailableLabel->setText(tr("systemd required (%1)").arg(reason));
        this->ui->statusLabel->setText(tr("Services unavailable"));
    } else if (!error.isEmpty())
    {
        this->ui->tableView->setVisible(false);
        this->ui->unavailableLabel->setVisible(true);
        this->ui->unavailableLabel->setText(tr("Failed to query services: %1").arg(error));
        this->ui->statusLabel->setText(tr("Services unavailable"));
    } else
    {
        const UIHelper::TableSelectionSnapshot snapshot = UIHelper::CaptureTableSelection(
            this->ui->tableView,
            OS::ServiceModel::ColService,
            [this](const QModelIndex &proxyKeyIndex) -> QVariant
            {
                const QModelIndex srcIdx = this->m_proxy->mapToSource(proxyKeyIndex);
                if (!srcIdx.isValid())
                    return {};
                return this->m_model->data(srcIdx, Qt::UserRole);
            });

        this->ui->unavailableLabel->setVisible(false);
        this->ui->tableView->setVisible(true);
        this->m_model->SetServices(services);
        this->ui->statusLabel->setText(tr("Services: %1").arg(services.size()));

        UIHelper::RestoreTableSelection(
            this->ui->tableView,
            OS::ServiceModel::ColService,
            this->m_model->rowCount(),
            [this](int row) -> QModelIndex { return this->m_model->index(row, OS::ServiceModel::ColService); },
            [this](const QModelIndex &sourceIndex) -> QModelIndex { return this->m_proxy->mapFromSource(sourceIndex); },
            [this](const QModelIndex &sourceKeyIndex) -> QVariant { return this->m_model->data(sourceKeyIndex, Qt::UserRole); },
            snapshot);
        if (!this->m_pendingSelection.isEmpty())
            this->selectPending();
    }

    if (this->m_active && this->m_refreshPending && !CFG->RefreshPaused)
    {
        this->m_refreshPending = false;
        QMetaObject::invokeMethod(this, &ServicesWidget::startRefresh, Qt::QueuedConnection);
    }
}

void ServicesWidget::onHeaderContextMenu(const QPoint &pos)
{
    this->showHeaderContextMenu(this->ui->tableView->horizontalHeader(), OS::ServiceModel::ColCount, [this](int col)
    {
        return this->m_model->headerData(col, Qt::Horizontal).toString();
    }, pos);
}

void ServicesWidget::onTableContextMenu(const QPoint &pos)
{
    this->m_tableContextMenuOpen = true;

    const QModelIndex clickedIndex = this->ui->tableView->indexAt(pos);
    QMenu menu(this);
    this->fillMenu(&menu, clickedIndex.isValid() ? clickedIndex : this->ui->tableView->currentIndex());
    menu.exec(this->ui->tableView->viewport()->mapToGlobal(pos));

    this->m_tableContextMenuOpen = false;
    if (!this->m_detailed && this->m_active && this->m_refreshPending && !CFG->RefreshPaused)
        this->startRefresh();
}

void ServicesWidget::FillMenu(QMenu *menu)
{
    this->fillMenu(menu, this->ui->tableView->currentIndex());
}

void ServicesWidget::fillMenu(QMenu *menu, const QModelIndex &targetIndex)
{
    const bool hasTargetCell = targetIndex.isValid();
    const QModelIndexList selectedRowsIdx = this->ui->tableView->selectionModel()->selectedRows();
    QList<int> selectedRows;
    selectedRows.reserve(selectedRowsIdx.size());
    for (const QModelIndex &idx : selectedRowsIdx)
        selectedRows.append(idx.row());
    std::sort(selectedRows.begin(), selectedRows.end());
    const bool hasSelectedRows = !selectedRows.isEmpty();
    const bool multipleRowsSelected = selectedRows.size() > 1;
    const bool hasRowTarget = hasTargetCell || hasSelectedRows;
    const QModelIndex sourceTargetIndex = this->sourceIndexFromProxy(targetIndex);
    const QString targetUnit = this->serviceUnitFromSourceIndex(sourceTargetIndex);
    const bool hasSingleTargetService = !targetUnit.isEmpty() && !multipleRowsSelected;

    // Windows 7 order: Start Service, Stop Service, Go to Process
    pid_t targetPid = 0;
    if (sourceTargetIndex.isValid())
        targetPid = static_cast<pid_t>(this->m_model->data(sourceTargetIndex.sibling(sourceTargetIndex.row(), OS::ServiceModel::ColPid), Qt::UserRole).toLongLong());

    QAction *startServiceAct = menu->addAction(tr("Start Service"));
    startServiceAct->setEnabled(hasSingleTargetService);
    connect(startServiceAct, &QAction::triggered, this, [this, targetUnit]()
    {
        this->manageServiceUnit(targetUnit, OS::ServiceHelper::UnitAction::Start, tr("start"));
    });
    QAction *stopServiceAct = menu->addAction(tr("Stop Service"));
    stopServiceAct->setEnabled(hasSingleTargetService);
    connect(stopServiceAct, &QAction::triggered, this, [this, targetUnit]()
    {
        this->manageServiceUnit(targetUnit, OS::ServiceHelper::UnitAction::Stop, tr("stop"));
    });
    QAction *goToProcessAct = menu->addAction(tr("Go to Process"));
    goToProcessAct->setEnabled(hasSingleTargetService && targetPid > 0);
    connect(goToProcessAct, &QAction::triggered, this, [this, targetPid]()
    {
        emit this->goToProcessRequested(targetPid);
    });

    // The Windows 7 tab offers only those three
    if (!this->m_detailed)
        return;
    menu->addSeparator();

    QMenu *copyMenu = menu->addMenu(tr("Copy"));

    QAction *copyRowAct = copyMenu->addAction(tr("Entire row"));
    copyRowAct->setEnabled(hasRowTarget);
    connect(copyRowAct, &QAction::triggered, this, [this, targetIndex, selectedRows, multipleRowsSelected]()
    {
        if (multipleRowsSelected)
        {
            QGuiApplication::clipboard()->setText(UIHelper::GetVisibleRowsText(this->ui->tableView, selectedRows));
            return;
        }

        const int row = targetIndex.isValid() ? targetIndex.row() : selectedRows.value(0, -1);
        QGuiApplication::clipboard()->setText(UIHelper::GetVisibleRowText(this->ui->tableView, row));
    });

    QAction *copyCellAct = copyMenu->addAction(tr("Selected cell"));
    copyCellAct->setEnabled(hasTargetCell && !multipleRowsSelected);
    connect(copyCellAct, &QAction::triggered, this, [this, targetIndex]()
    {
        QGuiApplication::clipboard()->setText(this->ui->tableView->model()->data(targetIndex, Qt::DisplayRole).toString());
    });

    QAction *restartAct = menu->addAction(tr("Restart"));
    restartAct->setEnabled(hasSingleTargetService);
    connect(restartAct, &QAction::triggered, this, [this, targetUnit]()
    {
        this->manageServiceUnit(targetUnit, OS::ServiceHelper::UnitAction::Restart, tr("restart"));
    });

    QAction *reloadAct = menu->addAction(tr("Reload"));
    reloadAct->setEnabled(hasSingleTargetService);
    connect(reloadAct, &QAction::triggered, this, [this, targetUnit]()
    {
        this->manageServiceUnit(targetUnit, OS::ServiceHelper::UnitAction::Reload, tr("reload"));
    });

    QAction *tryRestartAct = menu->addAction(tr("Try Restart"));
    tryRestartAct->setEnabled(hasSingleTargetService);
    connect(tryRestartAct, &QAction::triggered, this, [this, targetUnit]()
    {
        this->manageServiceUnit(targetUnit, OS::ServiceHelper::UnitAction::TryRestart, tr("try restart"));
    });

    QAction *reloadOrRestartAct = menu->addAction(tr("Reload Or Restart"));
    reloadOrRestartAct->setEnabled(hasSingleTargetService);
    connect(reloadOrRestartAct, &QAction::triggered, this, [this, targetUnit]()
    {
        this->manageServiceUnit(targetUnit, OS::ServiceHelper::UnitAction::ReloadOrRestart, tr("reload or restart"));
    });

}

QModelIndex ServicesWidget::sourceIndexFromProxy(const QModelIndex &proxyIndex) const
{
    if (!proxyIndex.isValid())
        return {};
    return this->m_proxy->mapToSource(proxyIndex);
}

QString ServicesWidget::serviceUnitFromSourceIndex(const QModelIndex &sourceIndex) const
{
    if (!sourceIndex.isValid())
        return {};
    const QModelIndex unitIndex = sourceIndex.sibling(sourceIndex.row(), OS::ServiceModel::ColService);
    if (!unitIndex.isValid())
        return {};
    return this->m_model->data(unitIndex, Qt::UserRole).toString();
}

void ServicesWidget::SetCommandBarMode()
{
    this->m_headerPersistenceEnabled = false;
    if (this->m_buttonRow)
        this->m_buttonRow->hide();
    // Windows 11's columns and widths: Name 180, PID 48, Description 500,
    // Status 100, Group 100, the room right of them empty [TM11]
    QTableView *tv = this->ui->tableView;
    QHeaderView *hv = tv->horizontalHeader();
    Win7::StopFittingColumns(tv);
    const QVector<Win7::ColumnWidth> columns = {
        { OS::ServiceModel::ColService, 180 }, { OS::ServiceModel::ColPid, 48 }, { OS::ServiceModel::ColDescription, 500 },
        { OS::ServiceModel::ColActive, 100 }, { OS::ServiceModel::ColGroup, 100 } };
    for (int c = 0; c < hv->count(); ++c)
        hv->setSectionHidden(c, true);
    for (int i = 0; i < columns.size(); ++i)
    {
        hv->setSectionHidden(columns.at(i).Section, false);
        hv->setSectionResizeMode(columns.at(i).Section, QHeaderView::Interactive);
        hv->moveSection(hv->visualIndex(columns.at(i).Section), i);
        tv->setColumnWidth(columns.at(i).Section, Win7::Scaled(this, columns.at(i).Win7Width));
    }
    hv->setStretchLastSection(false);
}

void ServicesWidget::SetFilterText(const QString &text)
{
    this->m_proxy->setFilterFixedString(text);
}

QString ServicesWidget::SelectedUnit() const
{
    const QModelIndexList rows = this->ui->tableView->selectionModel()->selectedRows();
    if (rows.size() != 1)
        return QString();
    return this->serviceUnitFromSourceIndex(this->sourceIndexFromProxy(rows.first()));
}

void ServicesWidget::ManageSelected(OS::ServiceHelper::UnitAction action)
{
    QString label;
    switch (action)
    {
        case OS::ServiceHelper::UnitAction::Start:   label = tr("start"); break;
        case OS::ServiceHelper::UnitAction::Stop:    label = tr("stop"); break;
        case OS::ServiceHelper::UnitAction::Restart: label = tr("restart"); break;
        default:                                     label = tr("change"); break;
    }
    this->manageServiceUnit(this->SelectedUnit(), action, label);
}

void ServicesWidget::manageServiceUnit(const QString &unit, OS::ServiceHelper::UnitAction action, const QString &actionLabel)
{
    if (unit.isEmpty())
        return;

    QString error;
    if (!OS::ServiceHelper::ManageUnit(unit, action, &error))
    {
        QMessageBox::warning(this, tr("Service action failed"), tr("Failed to %1 service %2.\n\n%3").arg(actionLabel, unit, error));
    }

    if (this->m_active && !CFG->RefreshPaused)
        this->startRefresh();
}

void ServicesWidget::showHeaderContextMenu(QHeaderView *header, int columnCount, const std::function<QString(int)> &titleForColumn, const QPoint &pos)
{
    if (!header)
        return;

    QMenu menu(this);

    for (int col = 0; col < columnCount; ++col)
    {
        QAction *action = menu.addAction(titleForColumn(col));
        action->setCheckable(true);
        action->setChecked(!header->isSectionHidden(col));
        action->setData(col);
    }

    UIHelper::AddGlobalContextMenuItems(&menu, this);

    const QAction *chosen = menu.exec(header->mapToGlobal(pos));
    if (!chosen)
        return;

    const int col = chosen->data().toInt();
    if (chosen->isChecked())
        header->showSection(col);
    else
        header->hideSection(col);

    this->saveHeaderState();
}

void ServicesWidget::saveHeaderState() const
{
    if (!this->m_headerPersistenceEnabled)
        return;

    if (this->ui && this->ui->tableView && this->ui->tableView->horizontalHeader())
        CFG->ServicesHeaderState = this->ui->tableView->horizontalHeader()->saveState();
}
