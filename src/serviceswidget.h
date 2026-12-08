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

#ifndef SERVICESWIDGET_H
#define SERVICESWIDGET_H

#include "os/service.h"
#include "os/servicehelper.h"
#include "os/servicemodel.h"
#include "os/servicefilterproxy.h"

#include <QHeaderView>
#include <QObject>
#include <QThread>
#include <QTimer>
#include <QWidget>

#include <functional>

class QMenu;

QT_BEGIN_NAMESPACE
namespace Ui
{
    class ServicesWidget;
}
QT_END_NAMESPACE

class ServiceRefreshWorker : public QObject
{
    Q_OBJECT

    public slots:
        void fetch(quint64 token);

    signals:
        void fetched(quint64 token, bool systemdAvailable, const QString &reason, const QList<OS::Service> &services, const QString &error);
};

class ServicesWidget : public QWidget
{
    Q_OBJECT

    public:
        //! detailed=false: the Windows 7 Services tab (Name, PID, Description,
        //! Status, Group and a "Services..." button); detailed=true: the full
        //! list with search and every systemd column, used by "Services...".
        explicit ServicesWidget(QWidget *parent = nullptr, bool detailed = false);
        ~ServicesWidget();
        void SetActive(bool active);
        bool IsActive() const { return this->m_active; }
        //! Selects a service ("sshd" or "sshd.service"), now or after the next refresh.
        void SelectService(const QString &name);
        //! View > Refresh Now (also while paused).
        void RefreshNow();
        void SetInterval(int ms);
        //! The Services page of the Windows 11 layout: no "Services..."
        //! button (the command bar has it) and nothing saved, so the
        //! Services tab keeps its columns.
        void SetCommandBarMode();
        //! The search box of the Windows 11 layout.
        void SetFilterText(const QString &text);
        //! The selected service unit, or an empty string.
        QString SelectedUnit() const;
        //! Start, Stop or Restart for the selected service.
        void ManageSelected(OS::ServiceHelper::UnitAction action);
        //! The context menu for the selected service (the "More" button of
        //! the Windows 11 Services page).
        void FillMenu(QMenu *menu);

    private slots:
        void onTimerTick();
        void onHeaderContextMenu(const QPoint &pos);
        void onRefreshFinished(quint64 token, bool systemdAvailable, const QString &reason, const QList<OS::Service> &services, const QString &error);
        void onTableContextMenu(const QPoint &pos);

    signals:
        void requestRefresh(quint64 token);
        void servicesWindowRequested();
        void goToProcessRequested(pid_t pid);
        void selectionChanged();

    private:
        void fillMenu(QMenu *menu, const QModelIndex &targetIndex);

        Ui::ServicesWidget *ui;
        OS::ServiceModel      *m_model { nullptr };
        OS::ServiceFilterProxy *m_proxy { nullptr };
        QTimer             *m_refreshTimer { nullptr };
        QThread            *m_workerThread { nullptr };
        ServiceRefreshWorker *m_worker { nullptr };
        bool                m_active { false };
        bool                m_detailed { false };
        bool                m_tableContextMenuOpen { false };
        bool                m_refreshInFlight { false };
        bool                m_refreshPending { false };
        bool                m_headerPersistenceEnabled { false };
        quint64             m_refreshToken { 0 };
        QString             m_pendingSelection;
        QWidget            *m_buttonRow { nullptr };   ///< "Services..." (the Windows 7 tab)

        bool selectPending();
        void startRefresh();
        QModelIndex sourceIndexFromProxy(const QModelIndex &proxyIndex) const;
        QString serviceUnitFromSourceIndex(const QModelIndex &sourceIndex) const;
        void manageServiceUnit(const QString &unit, OS::ServiceHelper::UnitAction action, const QString &actionLabel);
        void showHeaderContextMenu(QHeaderView *header, int columnCount, const std::function<QString(int)> &titleForColumn, const QPoint &pos);
        void saveHeaderState() const;
};

#endif // SERVICESWIDGET_H
