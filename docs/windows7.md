# The Windows 7 look: sources and measurements

TuxManager7 copies the Windows 7 Task Manager (taskmgr 6.1, English UI).
Every text, default and layout value below comes from a source listed at the
end of this page, or was measured on the reference screenshots listed there.
Choices that have no source are listed in their own section, so they can be
corrected when a source turns up.

No Windows file, icon, font or screenshot is part of this repository. The
screenshots in the README are of TuxManager7 itself.

## Window, menus and options

- Window title "Windows Task Manager" [LAB][KB].
- Menu bar File, Options, View, Windows, Help. The Windows menu is shown on the
  Applications tab only [F1–F6][RA].
- File: New Task (Run...), separator, Exit Task Manager [KB][WRC].
- Options: Always On Top (on), Minimize On Use (on), Hide When Minimized (off)
  [BG]. Minimize On Use minimizes Task Manager after Switch To [BI]. Hide When
  Minimized leaves only the CPU icon in the notification area [M2]. The Users
  tab adds Show Full Account Name and the Networking tab adds Tab Always Active
  [TR2].
- View: Refresh Now and Update Speed (High, Normal, Low, Paused) [RA]. High is
  twice a second and Low every 4 seconds [GI][RA][IO]. F5 refreshes while
  paused [GI]. Normal is disputed, see the last section.
- View, per tab:
  - Applications: Large Icons, Small Icons, Details (default) [TL].
  - Processes: Select Columns... [M1].
  - Performance: CPU History (One Graph, All CPUs / One Graph Per CPU)
    [MW][QC][WRC] and Show Kernel Times [TR2].
  - Networking: Select Columns [WP] and Network Adapter History (Bytes Sent,
    Bytes Received, Bytes Total) [TR2][TL][ED][ET].
  - Users: Select Columns [GI].
- Windows: Tile Horizontally, Tile Vertically, Minimize, Maximize, Cascade,
  Bring To Front, in the order of the Windows resource file [WRC][RA][XW].
- Help: Task Manager Help Topics and About Task Manager [KB2][NV][WP11].
- Notification area menu: Restore, Close, separator, Always on Top [WRC].
- Double-clicking the empty part of the window hides or shows the menu bar,
  tabs and status bar [M2].
- One Task Manager at a time: starting it again (Ctrl+Shift+Esc, the taskbar
  menu) shows the running one; a new one starts only if the running one does
  not answer [SU980][ROS].

## Tabs

- Order: Applications, Processes, Services, Performance, Networking, Users
  [TN][WA]. Applications is shown first [TR1].
- Applications: columns Task and Status ("Running") [WP][F1]; buttons End
  Task [M4], Switch To and New Task... [LAB][F1]. Task Manager does not list
  its own window [F1].
- Applications menu on a task: Switch To, Bring To Front, Minimize, Maximize,
  End Task, Create Dump File, Go To Process [ITE][VO]. Tile and Cascade apply
  to several selected tasks [VO]. TuxManager7 leaves out Create Dump File.
- Processes: default columns Image Name, User Name, CPU, Memory (Private
  Working Set), Description [BC][LAB][F2], sorted by Image Name. Buttons "Show
  processes from all users" with the UAC shield [M1][F2] and End Process [M3].
- Process menu: Open File Location, End Process, End Process Tree, Debug, UAC
  Virtualization, Create Dump File, Set Priority, Set Affinity..., Properties,
  Go to Service(s) [DE][OS][MSQ3]. Priorities Realtime, High, AboveNormal,
  Normal, BelowNormal, Low [SY][TRP]. TuxManager7 leaves out Debug, UAC
  Virtualization and Create Dump File, which have no Linux counterpart.
- Select Columns dialog: title "Select Process Page Columns" [LAB][SH][DL],
  text "Select the columns that will appear on the Process page of the Task
  Manager." [NV][WPO].
- Services: columns Name, PID, Description, Status, Group [F3]; button
  Services... with the shield [BC][F3]; Go to Process on a service [SH].
- Performance: boxes CPU Usage, CPU Usage History, Memory, Physical Memory
  Usage History [BC][AP]. Physical Memory (MB): Total, Cached, Available,
  Free. Kernel Memory (MB): Paged, Nonpaged. System: Handles, Threads,
  Processes, Up Time, Commit (MB) [SH][W7U][I1]. Button Resource Monitor...
  [SH][I1].
- Networking: one graph per adapter, titled with its name [DA][F5]. The graph
  plots utilization in percent of the link speed [QN] and rescales by itself
  [SU2]. Scale labels such as "1 %", "0.50 %", "0 %" [F5]. Columns Adapter
  Name, Network Utilization, Link Speed, State [WP][F5]. Bytes Sent is red,
  Bytes Received yellow and Bytes Total green; Total is on by default
  [TRN][ET][JH].
- Users: columns User, ID, Status, Client Name, Session [F6][GI]; buttons
  Disconnect, Logoff, Send Message... [F6][LAB].
- Status bar: "Processes: N", "CPU Usage: N%", "Physical Memory: N%" [I1][BC].

## Dialogs

- End Process: "Do you want to end %s?", then "If an open program is
  associated with this process, it will close and you will lose any unsaved
  data. If you end a system process, it might result in system instability.
  Are you sure you want to continue?", button "End process" [WDC][PHY][MSQ1].
- End Process Tree: "Do you want to end the process tree of %s?", then "If
  open programs or processes are associated with this process tree, they will
  close and you will lose any unsaved data. If you end a system process, it
  might result in system instability. Are you sure you want to continue?",
  button "End process tree" [WDC][BD].
- Errors: "Unable to Terminate Process" [WRC][RW], "Unable to Change Priority"
  [WRC][TC][JA] and "Unable to Access or Set Process Affinity" [WRC][SC], each
  with "The operation could not be completed." and "Access is denied."
  [RW][JA][SC].
- Affinity: title "Processor Affinity", text "Which processors are allowed to
  run name?" [PCP][GOG], entries "<All Processors>" [CH] and one per CPU.
  "Invalid Option" and "The process must have affinity with at least one
  processor" [WRC].

## Graph colours and sizes (measured on [I1] and [F4])

- Background #000000; grid #008040, 1 px lines every 12 px.
- CPU line #00FF00, kernel line #FF0000 [TR2][WP], memory history line
  #0080FF.
- Meters: two columns of LED bars at a 3 px pitch, lit #00FF00, unlit
  #008000, text #00FF00.
- Networking: scale labels and axis #FFFF00; horizontal lines every 1/7 of the
  graph height, counted from the bottom.
- 2 px per sample, 2 px pen.

## Layout (measured on [F1]–[F6], 412×459 px windows)

- Client area about 396×421 px. The tab control sits 5 px inside the client
  area. Tab and page border #898C95.
- List pages (Applications, Processes, Services, Users): the list starts 17 px
  from the left page border, 16 px from the top and 13 px from the right.
  Buttons are 76×21 px, 8 px apart, 7 px below the list and 15 px above the
  bottom border.
- List header 24 px high. Unsorted section: white top, then #F7F8FA to
  #F1F2F4, bottom line #D5D5D5. Sorted section: white top line, then #F2F9FC,
  then #E1F1F9 to #D8ECF6, border #96D9F9 on the left, right and bottom. Sort
  arrow 7×4 px at the top centre, pointing up when ascending. Labels start
  5–7 px into the column, left aligned, cut with "...".
- List body: a vertical line #EBF4FE at the right edge of every column, no
  horizontal lines; rows 17 px.
- Column widths in px, which fill the list less the width of a scroll bar:
  Processes 91/64/33/70/74, Services 80/40/80/52/80, Users 81/35/60/78/78,
  Applications 272/60, Networking 100/96/60/90.
- Status bar: top line #919191, then a white line, background #F1EDED; panes
  103 and 130 px, separated by 1 px #D7D7D7 lines; size grip on the right.
- Performance: boxes 15 px from the left page border, 13 px from the right,
  12 px from the top and 15 px from the bottom. CPU Usage box 90 px wide, 15 px
  from the history box; meter 9 px inside its box. The figures form two equal
  columns 13 px apart; Kernel Memory sits under Physical Memory; Resource
  Monitor... spans the right column, 16 px under System.
- Networking: margins 9, 13, 7 and 2 px; 7 px between the graph box and the
  table; the graph is 6 px inside its box on the left and 7 px on the right.
- Font: Segoe UI 9 pt, a 16 px line at 96 dpi ((2210 + 514) / 2048 em of
  12 px; Selawik shares these metrics [SW]). TuxManager7 scales every value
  above by the height of the system font divided by 16.

## Choices without a source

- Update Speed Normal: every 2 seconds per [GI], [RA] and a Windows 7 user in
  [QN]; every second per [IO] and the Microsoft answer in [QN]. TuxManager7
  uses 1 second.
- The graph grid scrolls with the samples. The grid offset differs between
  reference captures, which fits a scrolling grid, but no text says so.
- The descending sort arrow is the ascending one flipped.
- The Task column takes the extra width when the window grows.
- A sorted header section keeps the theme's look while hovered or pressed.
- The page content starts 4 px inside the page border, which is the frame of
  the Kvantum theme of Win7Nux; the margins above are measured from the
  border.
- The window is as wide as the tab row needs and keeps the 421:396 shape of
  the Windows 7 window.
- The Select Columns dialogs of the Networking and Users tabs use "Select
  Columns" and "Select the columns that will appear in the table.".
- The keyboard menu (Menu key, Shift+F10) opens at the selected row.
- The separators of the process menu split it into the groups listed above.
- Applications and Networking are sorted by name, as on the reference
  screenshots; clicking a header reverses the order.

## Sources

Microsoft and archived Microsoft pages:

- M1 https://web.archive.org/web/20130126001701/http://windows.microsoft.com/en-US/windows7/What-do-the-Task-Manager-memory-columns-mean
- M2 https://web.archive.org/web/20130225144551/http://windows.microsoft.com/en-US/windows7/Using-Task-Manager-frequently-asked-questions
- M3 https://web.archive.org/web/20121114091639/http://windows.microsoft.com/en-US/windows7/End-a-process
- M4 https://web.archive.org/web/20130118002606/http://windows.microsoft.com/en-US/windows7/Exit-a-program-that-isnt-responding
- KB https://learn.microsoft.com/en-us/troubleshoot/windows-client/performance/running-exe-starts-another-program
- KB2 https://mskb.pkisolutions.com/kb/323527 (Microsoft KB 323527, mirror)
- QC https://learn.microsoft.com/en-us/answers/a/2948749
- QN https://learn.microsoft.com/en-us/answers/questions/2497895/task-manager-network-what-is-it-actually-telling-y
- MSQ1 https://learn.microsoft.com/en-us/answers/questions/2568268/icon-removing-from-windows-7-notification-area
- MSQ3 https://learn.microsoft.com/en-us/answers/questions/2535460/abnormally-high-cpu-usage-from-svchost-exe-solved
- AP https://techcommunity.microsoft.com/blog/askperf/finally-a-windows-task-manager-performance-tab-blog/375332
- JH https://learn.microsoft.com/en-us/archive/blogs/jhoward/task-manager-additional-network-information
- SW https://github.com/microsoft/Selawik

Resource files and string tables:

- WRC https://gitlab.winehq.org/wine/wine/-/raw/master/programs/taskmgr/taskmgr.rc
- WP11 https://www.winehq.org/pipermail/wine-patches/2011-April/100878.html
- WPO https://git.qvq.network/mirrors/wine/-/blob/wine-5.0.3/po/en_US.po?ref_type=tags
- WDC https://windows10dll.nirsoft.net/wdc_dll.html
- NV https://m.blog.naver.com/dnhcom/220435935344 (Microsoft English–Korean Task Manager glossary)

Guides, labs and books:

- LAB https://itexamanswers.net/6-1-1-5-lab-task-manager-in-windows-7-and-vista-answers.html
- ITE https://itexamanswers.net/11-1-3-4-lab-work-with-task-manager-instruction-answers-ite-v7-0.html
- DL https://www.dell.com/support/kbdoc/en-ag/000139671/how-to-use-task-manager-in-windows-7-on-your-dell-pc
- SH https://web.archive.org/web/20111225131402/http://www.techrepublic.com/blog/window-on-windows/reap-the-benefits-of-windows-7s-task-manager/2576
- TR1 https://web.archive.org/web/20101231203740/http://www.techradar.com/news/computing/pc/15-task-manager-tips-for-a-faster-pc-649623
- TR2 https://web.archive.org/web/20121117182245/http://www.techradar.com/news/computing/pc/15-task-manager-tips-for-a-faster-pc-649623/2
- W7U https://cdn.ttgtmedia.com/searchSystemsChannel/downloads/Tuning_Windows_7s_performance_CH06.pdf
- GI https://www.giac.org/paper/gcfa/3009/name-uncover-meaning-windows-files-processes/115232
- TN https://windows.tips.net/T012208_Understanding_the_Task_Manager.html
- WA https://winaero.com/get-classic-old-task-manager-in-windows-10/
- TL https://techlogon.com/how-to-customize-windows-task-manager-and-change-its-colors/
- RA https://rasekhoon.net/article/show/169426
- WP https://en.wikipedia.org/w/index.php?title=Windows_Task_Manager&oldid=471713485
- BC https://www.bleepingcomputer.com/tutorials/how-to-use-the-windows-task-manager/
- BG https://blog.bitsofgenius.com/?p=487
- XW http://xpwasmyidea.blogspot.com/2011/10/how-microsoft-broke-task-manager-in.html
- DA https://voyager.deanza.edu/~hso/cis170f/lecture/ch10/win04/other.html
- VO https://voer.edu.vn/m/windows-task-manager/f62bfe14
- IO https://tutorial.wmlcloud.com/windows_7/Monitoring-Performance-in-Real-Time-(part-1)---Using-Windows-Task-Manager.aspx (Windows 7 Inside Out; offline, seen in a search snippet)
- BI https://guides.wmlcloud.com/technology/windows-7---managing-programs-and-processes---getting-to-know-task-manager,-choosing-task-manager-views.aspx (Windows 7 Bible; offline, seen in a search snippet)

Forums and articles:

- MW https://www.mathworks.com/matlabcentral/answers/45127-home-pc-or-workstation-for-matlab
- SU2 https://superuser.com/questions/504408
- SU980 https://superuser.com/questions/980662/open-multiple-instances-of-taskmanager
- ROS https://reactos.org/archives/public/ros-dev/2009-February/011145.html
- ED https://edracing.com/edr/Data-usage.php
- ET https://www.elitetrader.com/et/threads/broadband-speed-upgrade-question.205587/
- TRN https://www.techrepublic.com/forums/discussions/how-does-a-web-page-consume-resources/
- TRP https://www.techrepublic.com/forums/discussions/start-program-with-realtime-priority-by-default/
- SY https://www.syschat.com/how-to-set-the-processes-priority-2380.html
- PHY https://phy25.com/blog/archives/bf-calls-office-and-browser.html
- BD https://www.blogsdna.com/36493/fix-swtor-this-application-has-encountered-an-unspecified-error.htm
- TC https://techcult.com/fix-unable-to-change-process-priority-in-task-manager/
- JA https://www.justanswer.com/computer/52fkn-hello-quite-visually-impaired-use-windows.html
- RW https://raywoodcockslatest.wordpress.com/2016/03/20/unable-to-terminate/
- SC https://steamcommunity.com/app/418460/discussions/1/1694914735990039356/
- PCP https://pcpartpicker.com/forums/topic/360436-how-can-i-choose-which-cores-for-programs-to-utilize
- GOG https://www.gog.com/forum/call_of_juarez/call_of_juarez_gunslinger_black_borders_and_stuttering
- DE https://talk.dengine.net/discussion/1232/doomsday-engine-menu-will-not-open
- OS https://oangsun.blogspot.com/2018/09/solusi-action-can-be-completed-because.html
- CH https://forums.chaos.com/t/processor-affinity-with-3-40/59397

Reference screenshots (measured, not copied):

- I1 https://upload.wikimedia.org/wikipedia/en/8/81/Win7-tskman-perf.png
- F1 https://images.tips.net/S15/Figs/T12208F1.png (Applications)
- F2 https://images.tips.net/S15/Figs/T12208F2.png (Processes)
- F3 https://images.tips.net/S15/Figs/T12208F3.png (Services)
- F4 https://images.tips.net/S15/Figs/T12208F4.png (Performance)
- F5 https://images.tips.net/S15/Figs/T12208F5.png (Networking)
- F6 https://images.tips.net/S15/Figs/T12208F6.png (Users)

KDE sources used for the window commands (KWin 6.8 scripting):

- https://invent.kde.org/plasma/kwin/-/raw/Plasma/6.8/src/window.h
- https://invent.kde.org/plasma/kwin/-/raw/Plasma/6.8/src/scripting/workspace_wrapper.h
