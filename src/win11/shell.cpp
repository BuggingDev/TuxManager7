/*
 * Tux Manager - Linux system monitor
 * Copyright (C) 2026 Petr Bena <petr@bena.rocks>
 * Windows 7 edition: Copyright (C) 2026 BuggingDev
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

#include "shell.h"

#include "apphistorypage.h"
#include "perfpage.h"
#include "processespage.h"
#include "startuppage.h"
#include "win11widgets.h"
#include "../configuration.h"
#include "../os/appregistry.h"
#include "../os/processmodel.h"
#include "../os/servicehelper.h"
#include "../os/servicemodel.h"
#include "../processeswidget.h"
#include "../serviceswidget.h"

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTableView>
#include <QVBoxLayout>

#include <functional>

using namespace Win11;

namespace
{
    const char SETTINGS_START_PAGE[] = "Win11StartPage";
    const char SETTINGS_NAV_OPEN[] = "Win11NavOpen";

    //! The pages that came from the Windows 7 tabs fit the content card: no
    //! margins of a tab page, no frame around the list.
    void fitIntoContent(QWidget *page)
    {
        if (QLayout *layout = page->layout())
            layout->setContentsMargins(0, 0, 0, 0);
        const QList<QAbstractScrollArea *> views = page->findChildren<QAbstractScrollArea *>();
        for (QAbstractScrollArea *view : views)
            view->setFrameShape(QFrame::NoFrame);
    }
}

Shell::Shell(OS::ProcessRefreshService *service, const SettingsActions &actions, QWidget *parent)
    : QWidget(parent), m_service(service), m_actions(actions)
{
    this->m_registry = new OS::AppRegistry(this);
    this->m_interval = CFG->RefreshRateMs;
    this->setFont(UiFont(this, Metrics::TextSize));
    // The geometry is set by hand; this keeps the search row and a few rows in view
    this->setMinimumSize(Px(this, 480), Px(this, 320));

    this->m_search = new SearchBox(this);
    this->m_switchLayout = new CommandButton(QIcon::fromTheme(QStringLiteral("start-here")), tr("Windows 7 layout"), this);
    this->m_switchLayout->setToolTip(tr("Switch to the Windows 7 layout (Ctrl+Shift+L)"));
    connect(this->m_switchLayout, &QToolButton::clicked, this, &Shell::switchLayoutRequested);
    this->m_nav = new NavigationPane(this);
    this->m_card = new Card(this);

    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    this->m_startPage = qBound(0, s.value(QLatin1String(SETTINGS_START_PAGE), int(PageProcesses)).toInt(), int(PageServices));
    this->m_navOpen = s.value(QLatin1String(SETTINGS_NAV_OPEN), true).toBool();
    s.endGroup();

    // A slot per page: the page is built into it when first shown
    for (int page = 0; page < PageCount; ++page)
    {
        auto *slot = new QWidget(this->m_card->Pages());
        auto *layout = new QVBoxLayout(slot);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        this->m_card->Pages()->addWidget(slot);
        this->m_slots[page] = slot;
    }

    // Navigation pane: the pages, and at its foot Settings
    const char *const icons[] = { "applications-system", "utilities-system-monitor", "document-open-recent",
                                  "media-playback-start", "system-users", "view-list-details",
                                  "preferences-system-services", "preferences-system" };
    const char16_t glyphs[] = { Glyph::Processes, Glyph::Performance, Glyph::AppHistory, Glyph::Startup,
                                Glyph::Users, Glyph::Details, Glyph::Services, Glyph::Settings };
    for (int page = 0; page < PageCount; ++page)
        this->m_nav->AddEntry(page, QIcon::fromTheme(QLatin1String(icons[page])), glyphs[page], this->pageName(page), page == PageSettings);
    connect(this->m_nav, &NavigationPane::pageChosen, this, &Shell::setPage);
    connect(this->m_nav, &NavigationPane::menuButtonClicked, this, [this]()
    {
        if (this->width() >= Px(this, Metrics::NavExpandBreak))
        {
            this->m_navOpen = !this->m_navOpen;
            this->m_navPeek = false;
        } else
        {
            this->m_navPeek = !this->m_navPeek;
        }
        this->updateNavigation();
    });

    this->buildCommands();
    // Reuse snapshots from the other process pages even before History is opened.
    this->ensurePage(PageAppHistory);

    // The search box filters the page; Ctrl+F, Ctrl+E and F3 go to it
    connect(this->m_search, &QLineEdit::textChanged, this, &Shell::applySearch);
    for (const QKeySequence &keys : { QKeySequence(QKeySequence::Find), QKeySequence(Qt::CTRL | Qt::Key_E), QKeySequence(Qt::Key_F3) })
    {
        auto *shortcut = new QShortcut(keys, this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, [this]()
        {
            if (!this->m_search->isEnabled())
                return;
            this->m_search->setFocus(Qt::ShortcutFocusReason);
            this->m_search->selectAll();
        });
    }

    this->updateNavigation();
    this->setPage(this->m_startPage);
}

QSize Shell::DefaultSize(const QWidget *widget)
{
    return QSize(Px(widget, 1530), Px(widget, 870));
}

QString Shell::pageName(int page) const
{
    switch (page)
    {
        case PageProcesses:   return tr("Processes");
        case PagePerformance: return tr("Performance");
        case PageAppHistory:  return tr("App history");
        case PageStartup:     return tr("Startup apps");
        case PageUsers:       return tr("Users");
        case PageDetails:     return tr("Details");
        case PageServices:    return tr("Services");
        case PageSettings:    return tr("Settings");
        default:              return QString();
    }
}

// ── Commands ──────────────────────────────────────────────────────────────────

void Shell::buildCommands()
{
    QStackedWidget *stack = this->m_card->Commands();
    const auto add = [](QWidget *row, const char *icon, char16_t glyph, const QString &text)
    {
        auto *button = new CommandButton(QIcon::fromTheme(QLatin1String(icon)), text, row);
        button->SetGlyph(glyph);
        row->layout()->addWidget(button);
        return button;
    };
    // Every page but Settings starts with Run new task [B22557]
    for (int page = 0; page < PageCount; ++page)
    {
        auto *row = new QWidget(stack);
        auto *layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        stack->addWidget(row);
        this->m_rows[page] = row;
        if (page == PageSettings)
            continue;
        CommandButton *run = add(row, "window-new", Glyph::RunTask, tr("Run new task"));
        connect(run, &QToolButton::clicked, this, &Shell::runNewTaskRequested);
    }

    QWidget *row = this->m_rows[PageProcesses];
    row->layout()->addWidget(new CommandSeparator(row));
    this->m_endTask = add(row, "process-stop", Glyph::EndTask, tr("End task"));
    connect(this->m_endTask, &QToolButton::clicked, this, [this]()
    {
        if (this->m_processes)
            this->m_processes->EndTask();
    });
    this->m_efficiency = new CommandButton(QIcon::fromTheme(QStringLiteral("preferences-system-power-management"),
                                                            QIcon::fromTheme(QStringLiteral("battery"))), tr("Efficiency mode"), row);
    this->m_efficiency->SetGlyph(Glyph::Efficiency);
    row->layout()->addWidget(this->m_efficiency);
    this->m_efficiency->setCheckable(true);
    connect(this->m_efficiency, &QToolButton::clicked, this, [this]()
    {
        if (this->m_processes)
            this->m_processes->ToggleEfficiencyMode();
        this->updateCommands();
    });
    // The View options, under "More" as in Windows 11
    this->m_processesMore = new CommandButton(QIcon(), QString(), row);
    row->layout()->addWidget(this->m_processesMore);

    // "More" on the other pages, its menu filled as it opens; the
    // separators of each row are those of Windows 11 [TM11]
    const auto more = [this](QWidget *row, const std::function<void(QMenu *)> &fill)
    {
        auto *button = new CommandButton(QIcon(), QString(), row);
        row->layout()->addWidget(button);
        auto *menu = new QMenu(button);
        connect(menu, &QMenu::aboutToShow, this, [menu, fill]()
        {
            // Submenus of the last opening go with their actions
            qDeleteAll(menu->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly));
            menu->clear();
            fill(menu);
        });
        button->setMenu(menu);
        return button;
    };

    // Performance: Copy and the Resource Monitor
    row = this->m_rows[PagePerformance];
    row->layout()->addWidget(new CommandSeparator(row, true));
    more(row, [this](QMenu *menu)
    {
        QAction *copy = menu->addAction(tr("&Copy"), this, [this]()
        {
            if (this->m_performance)
                this->m_performance->Copy();
        });
        copy->setShortcut(QKeySequence::Copy);
        copy->setShortcutContext(Qt::WidgetShortcut);
        menu->addAction(tr("Open &Resource Monitor"), this, &Shell::resourceMonitorRequested);
    });

    row = this->m_rows[PageAppHistory];
    row->layout()->addWidget(new CommandSeparator(row, true));
    more(row, [this](QMenu *menu)
    {
        menu->addAction(tr("&Delete usage history"), this, [this]()
        {
            if (this->m_appHistory)
                this->m_appHistory->DeleteHistory();
        });
    });

    // Users: Disconnect, Manage user accounts, then "More" [TM11]
    row = this->m_rows[PageUsers];
    row->layout()->addWidget(new CommandSeparator(row));
    this->m_usersDisconnect = add(row, "system-lock-screen", Glyph::Disconnect, tr("Disconnect"));
    connect(this->m_usersDisconnect, &QToolButton::clicked, this, [this]()
    {
        if (this->m_users)
            this->m_users->Disconnect();
    });
    this->m_usersManage = new CommandButton(QIcon::fromTheme(QStringLiteral("system-users"),
                                                             QIcon::fromTheme(QStringLiteral("user-identity"))),
                                            tr("Manage user accounts"), row);
    this->m_usersManage->SetGlyph(Glyph::ManageAccounts);
    row->layout()->addWidget(this->m_usersManage);
    this->m_usersManage->setEnabled(ProcessesPage::CanManageAccounts());
    connect(this->m_usersManage, &QToolButton::clicked, this, []() { ProcessesPage::ManageAccounts(); });
    row->layout()->addWidget(new CommandSeparator(row, true));
    this->m_usersMore = new CommandButton(QIcon(), QString(), row);
    row->layout()->addWidget(this->m_usersMore);

    // Startup apps: Enable, Disable, Properties, then "More" [TM11]
    row = this->m_rows[PageStartup];
    row->layout()->addWidget(new CommandSeparator(row));
    this->m_startupEnable = add(row, "dialog-ok-apply", Glyph::Enable, tr("Enable"));
    connect(this->m_startupEnable, &QToolButton::clicked, this, [this]()
    {
        if (this->m_startup)
            this->m_startup->SetSelectedEnabled(true);
    });
    this->m_startupDisable = add(row, "dialog-cancel", Glyph::EndTask, tr("Disable"));
    connect(this->m_startupDisable, &QToolButton::clicked, this, [this]()
    {
        if (this->m_startup)
            this->m_startup->SetSelectedEnabled(false);
    });
    this->m_startupProperties = add(row, "document-properties", Glyph::Properties, tr("Properties"));
    connect(this->m_startupProperties, &QToolButton::clicked, this, [this]()
    {
        if (this->m_startup)
            this->m_startup->ShowProperties();
    });
    more(row, [this](QMenu *menu)
    {
        QAction *location = menu->addAction(tr("&Open file location"), this, [this]()
        {
            if (this->m_startup)
                this->m_startup->OpenFileLocation();
        });
        location->setEnabled(this->m_startup && this->m_startup->HasSelection());
    });

    row = this->m_rows[PageDetails];
    row->layout()->addWidget(new CommandSeparator(row));
    this->m_detailsEnd = add(row, "process-stop", Glyph::EndTask, tr("End task"));
    connect(this->m_detailsEnd, &QToolButton::clicked, this, [this]()
    {
        if (this->m_details)
            this->m_details->EndSelectedProcess();
    });
    // Details: End task, then "More" with the process menu [TM11]
    more(row, [this](QMenu *menu)
    {
        if (this->m_details)
            this->m_details->FillProcessMenu(menu);
    });

    row = this->m_rows[PageServices];
    row->layout()->addWidget(new CommandSeparator(row));
    this->m_serviceStart = add(row, "media-playback-start", Glyph::Start, tr("Start"));
    connect(this->m_serviceStart, &QToolButton::clicked, this, [this]()
    {
        if (this->m_services)
            this->m_services->ManageSelected(OS::ServiceHelper::UnitAction::Start);
    });
    this->m_serviceStop = add(row, "media-playback-stop", Glyph::Stop, tr("Stop"));
    connect(this->m_serviceStop, &QToolButton::clicked, this, [this]()
    {
        if (this->m_services)
            this->m_services->ManageSelected(OS::ServiceHelper::UnitAction::Stop);
    });
    this->m_serviceRestart = add(row, "view-refresh", Glyph::Restart, tr("Restart"));
    connect(this->m_serviceRestart, &QToolButton::clicked, this, [this]()
    {
        if (this->m_services)
            this->m_services->ManageSelected(OS::ServiceHelper::UnitAction::Restart);
    });
    row->layout()->addWidget(new CommandSeparator(row));
    CommandButton *openServices = add(row, "preferences-system-services", Glyph::OpenServices, tr("Open services"));
    connect(openServices, &QToolButton::clicked, this, &Shell::servicesWindowRequested);
    more(row, [this](QMenu *menu)
    {
        if (this->m_services)
            this->m_services->FillMenu(menu);
    });
}

// ── Pages ─────────────────────────────────────────────────────────────────────

void Shell::ensurePage(int page)
{
    QWidget *slot = this->m_slots[page];
    QWidget *built = nullptr;
    switch (page)
    {
        case PageProcesses:
            if (this->m_processes)
                return;
            this->m_processes = new ProcessesPage(this->m_service, this->m_registry, slot);
            this->m_processes->SetInterval(this->m_interval);
            this->m_processesMore->setMenu(this->m_processes->ViewMenu());
            connect(this->m_processes, &ProcessesPage::selectionChanged, this, &Shell::updateCommands);
            connect(this->m_processes, &ProcessesPage::goToDetailsRequested, this, &Shell::GoToProcess);
            connect(this->m_processes, &ProcessesPage::switchedTo, this, &Shell::switchedTo);
            built = this->m_processes;
            break;
        case PagePerformance:
            if (this->m_performance)
                return;
            this->m_performance = new PerformancePage(slot);
            slot->setFocusProxy(this->m_performance);
            built = this->m_performance;
            break;
        case PageAppHistory:
            if (this->m_appHistory)
                return;
            this->m_appHistory = new AppHistoryPage(this->m_service, this->m_registry, slot);
            this->m_appHistory->SetInterval(this->m_interval);
            built = this->m_appHistory;
            break;
        case PageStartup:
            if (this->m_startup)
                return;
            this->m_startup = new StartupPage(slot);
            connect(this->m_startup, &StartupPage::selectionChanged, this, &Shell::updateCommands);
            built = this->m_startup;
            break;
        case PageUsers:
            if (this->m_users)
                return;
            this->m_users = new ProcessesPage(this->m_service, this->m_registry, slot, ProcessesPage::ModeUsers);
            this->m_users->SetInterval(this->m_interval);
            this->m_usersMore->setMenu(this->m_users->ViewMenu());
            connect(this->m_users, &ProcessesPage::selectionChanged, this, &Shell::updateCommands);
            connect(this->m_users, &ProcessesPage::goToDetailsRequested, this, &Shell::GoToProcess);
            connect(this->m_users, &ProcessesPage::switchedTo, this, &Shell::switchedTo);
            built = this->m_users;
            break;
        case PageDetails:
            if (this->m_details)
                return;
            this->m_details = new ProcessesWidget(this->m_service, slot);
            this->m_details->SetDetailsPageMode();
            this->m_details->SetInterval(this->m_interval);
            fitIntoContent(this->m_details);
            if (auto *table = this->m_details->findChild<QTableView *>(QStringLiteral("tableView")))
            {
                // Windows 11 starts the Name label 10 px in here, 6 on Services [TM11]
                StylePlainTable(table, QIcon::fromTheme(QStringLiteral("application-x-executable")), 10,
                                { int(OS::ProcessModel::ColPid) });
            }
            connect(this->m_details, &ProcessesWidget::selectionChanged, this, &Shell::updateCommands);
            connect(this->m_details, &ProcessesWidget::goToServiceRequested, this, [this](const QString &service)
            {
                this->setPage(PageServices);
                if (this->m_services)
                    this->m_services->SelectService(service);
            });
            built = this->m_details;
            break;
        case PageServices:
            if (this->m_services)
                return;
            this->m_services = new ServicesWidget(slot, false);
            this->m_services->SetCommandBarMode();
            this->m_services->SetInterval(this->m_interval);
            fitIntoContent(this->m_services);
            if (auto *table = this->m_services->findChild<QTableView *>(QStringLiteral("tableView")))
            {
                StylePlainTable(table, QIcon::fromTheme(QStringLiteral("preferences-system-services"),
                                                        QIcon::fromTheme(QStringLiteral("preferences-system"))), 6,
                                { int(OS::ServiceModel::ColPid) });
            }
            connect(this->m_services, &ServicesWidget::selectionChanged, this, &Shell::updateCommands);
            connect(this->m_services, &ServicesWidget::goToProcessRequested, this, &Shell::GoToProcess);
            built = this->m_services;
            break;
        case PageSettings:
        {
            if (this->m_settings)
                return;
            QStringList names;
            for (int p = 0; p < PageSettings; ++p)
                names.append(this->pageName(p));
            this->m_settings = new SettingsPage(this->m_actions, names, this->m_startPage, slot);
            connect(this->m_settings, &SettingsPage::startPageChanged, this, [this](int start)
            {
                this->m_startPage = start;
                QSettings settings;
                settings.beginGroup(QStringLiteral("Win7"));
                settings.setValue(QLatin1String(SETTINGS_START_PAGE), start);
                settings.endGroup();
            });
            built = this->m_settings;
            break;
        }
        default:
            return;
    }
    slot->layout()->addWidget(built);
}

void Shell::setPage(int page)
{
    page = qBound(0, page, PageCount - 1);
    if (page == this->m_current)
        return;
    this->ensurePage(page);
    this->m_current = page;
    this->m_nav->SetCurrent(page);
    this->m_card->Pages()->setCurrentIndex(page);
    this->m_card->Commands()->setCurrentWidget(this->m_rows[page]);
    this->m_card->Title()->setText(this->pageName(page));
    // Settings has no card [TM11]
    this->m_card->SetPlain(page == PageSettings);
    // No search box on Performance and Settings, as in Windows 11 [TM11];
    // Users has one, with nothing to look for
    this->m_search->setVisible(page != PagePerformance && page != PageSettings);
    this->m_search->setEnabled(page != PageUsers);
    this->updateActivity();
    this->applySearch();
    this->updateCommands();
    emit this->pageChanged(page);
}

void Shell::keyPressEvent(QKeyEvent *event)
{
    if ((event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab) && (event->modifiers() & Qt::ControlModifier))
    {
        const bool back = event->key() == Qt::Key_Backtab || (event->modifiers() & Qt::ShiftModifier);
        this->setPage((this->m_current + (back ? PageCount - 1 : 1)) % PageCount);
        // The keys go on to the page, as in Windows 11
        this->FocusPage();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void Shell::FocusPage()
{
    QWidget *page = this->m_slots[qMax(0, this->m_current)];
    const QList<QAbstractItemView *> views = page->findChildren<QAbstractItemView *>();
    for (QAbstractItemView *view : views)
    {
        if (view->isVisibleTo(page) && view->focusPolicy() != Qt::NoFocus)
        {
            view->setFocus(Qt::OtherFocusReason);
            return;
        }
    }
    page->setFocus(Qt::OtherFocusReason);
}

// ── Geometry ──────────────────────────────────────────────────────────────────

void Shell::paintEvent(QPaintEvent *)
{
    // The face behind the search row, the pane and the card's rounded corner
    QPainter p(this);
    p.fillRect(this->rect(), Colors::Face());
}

void Shell::resizeEvent(QResizeEvent *)
{
    // Windows 11 folds the pane in narrow windows; widening forgets a pane opened by hand
    if (this->width() >= Px(this, Metrics::NavExpandBreak))
        this->m_navPeek = false;
    this->updateNavigation();
}

void Shell::updateNavigation()
{
    const bool wide = this->width() >= Px(this, Metrics::NavExpandBreak);
    this->m_nav->SetExpanded(wide ? this->m_navOpen : this->m_navPeek);
    this->relayout();
}

void Shell::relayout()
{
    const int w = this->width();
    const int h = this->height();
    const int row = Px(this, Metrics::TitleRow);

    // The search row: the way back to the Windows 7 layout at the right,
    // where Windows 11 has the window buttons, and the search box centred
    const QSize switchSize = this->m_switchLayout->sizeHint();
    const int switchLeft = w - Px(this, Metrics::CommandsRight) - switchSize.width();
    this->m_switchLayout->setGeometry(switchLeft, (row - switchSize.height()) / 2, switchSize.width(), switchSize.height());
    const int margin = Px(this, 8);
    const int room = qMax(0, switchLeft - 2 * margin);
    const int searchWidth = qMin(Px(this, Metrics::SearchWidth), room);
    const int searchLeft = qBound(margin, (w - searchWidth) / 2 - Px(this, Metrics::SearchShift), qMax(margin, switchLeft - margin - searchWidth));
    this->m_search->setGeometry(searchLeft, Px(this, Metrics::SearchTop), searchWidth, Px(this, Metrics::SearchHeight));

    const int nav = Px(this, this->m_nav->IsExpanded() ? Metrics::NavExpanded : Metrics::NavCompact);
    this->m_nav->setGeometry(0, row, nav, qMax(0, h - row));
    this->m_card->setGeometry(nav, row, qMax(0, w - nav), qMax(0, h - row));
}

// ── Refresh ───────────────────────────────────────────────────────────────────

void Shell::SetActive(bool active)
{
    if (this->m_active == active)
        return;
    this->m_active = active;
    this->updateActivity();
}

void Shell::updateActivity()
{
    // Only the page in view refreshes; pages stop before the next one starts
    const bool a = this->m_active;
    const int p = this->m_current;
    if (this->m_processes)
        this->m_processes->SetActive(a && p == PageProcesses);
    if (this->m_performance)
        this->m_performance->SetActive(a && p == PagePerformance);
    if (this->m_appHistory)
        this->m_appHistory->SetActive(a && p == PageAppHistory);
    if (this->m_startup)
        this->m_startup->SetActive(a && p == PageStartup);
    if (this->m_users)
        this->m_users->SetActive(a && p == PageUsers);
    if (this->m_details)
        this->m_details->SetActive(a && p == PageDetails);
    if (this->m_services)
        this->m_services->SetActive(a && p == PageServices);
}

void Shell::SetInterval(int ms)
{
    this->m_interval = ms;
    if (this->m_processes)
        this->m_processes->SetInterval(ms);
    if (this->m_appHistory)
        this->m_appHistory->SetInterval(ms);
    if (this->m_details)
        this->m_details->SetInterval(ms);
    if (this->m_services)
        this->m_services->SetInterval(ms);
    if (this->m_users)
        this->m_users->SetInterval(ms);
}

void Shell::RefreshNow()
{
    switch (this->m_current)
    {
        case PageProcesses:
            if (this->m_processes)
                this->m_processes->RefreshNow();
            break;
        case PagePerformance:
            if (this->m_performance)
                this->m_performance->RefreshNow();
            break;
        case PageAppHistory:
            if (this->m_appHistory)
                this->m_appHistory->RefreshNow();
            break;
        case PageStartup:
            if (this->m_startup)
                this->m_startup->RefreshNow();
            break;
        case PageDetails:
            if (this->m_details)
                this->m_details->RefreshNow();
            break;
        case PageServices:
            if (this->m_services)
                this->m_services->RefreshNow();
            break;
        case PageUsers:
            if (this->m_users)
                this->m_users->RefreshNow();
            break;
        default:
            break;
    }
}

void Shell::GoToProcess(pid_t pid)
{
    this->setPage(PageDetails);
    if (this->m_details)
        this->m_details->GoToProcess(pid);
}

void Shell::applySearch()
{
    const QString text = this->m_search->isEnabled() ? this->m_search->text() : QString();
    switch (this->m_current)
    {
        case PageProcesses:
            if (this->m_processes)
                this->m_processes->SetFilterText(text);
            break;
        case PageAppHistory:
            if (this->m_appHistory)
                this->m_appHistory->SetFilterText(text);
            break;
        case PageStartup:
            if (this->m_startup)
                this->m_startup->SetFilterText(text);
            break;
        case PageDetails:
            if (this->m_details)
                this->m_details->SetFilterText(text);
            break;
        case PageServices:
            if (this->m_services)
                this->m_services->SetFilterText(text);
            break;
        default:
            break;
    }
}

void Shell::updateCommands()
{
    const bool processes = this->m_processes != nullptr;
    this->m_endTask->setEnabled(processes && this->m_processes->CanEndTask());
    this->m_efficiency->setEnabled(processes && this->m_processes->CanUseEfficiencyMode());
    {
        const QSignalBlocker blocker(this->m_efficiency);
        this->m_efficiency->setChecked(processes && this->m_processes->EfficiencyModeOn());
    }
    this->m_usersDisconnect->setEnabled(this->m_users && this->m_users->CanDisconnect());
    const bool startup = this->m_startup && this->m_startup->HasSelection();
    const bool enabled = startup && this->m_startup->SelectedEnabled();
    this->m_startupEnable->setEnabled(startup && !enabled);
    this->m_startupDisable->setEnabled(enabled);
    this->m_startupProperties->setEnabled(startup);
    const bool process = this->m_details && this->m_details->SelectedPid() != 0;
    this->m_detailsEnd->setEnabled(process);
    const bool service = this->m_services && !this->m_services->SelectedUnit().isEmpty();
    this->m_serviceStart->setEnabled(service);
    this->m_serviceStop->setEnabled(service);
    this->m_serviceRestart->setEnabled(service);
}

void Shell::SaveSettings() const
{
    if (this->m_processes)
        this->m_processes->SaveSettings();
    if (this->m_users)
        this->m_users->SaveSettings();
    if (this->m_appHistory)
        this->m_appHistory->SaveSettings();
    if (this->m_startup)
        this->m_startup->SaveSettings();
    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    s.setValue(QLatin1String(SETTINGS_NAV_OPEN), this->m_navOpen);
    s.endGroup();
}
