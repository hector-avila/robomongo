#include "robomongo/gui/MainWindow.h"

#include <QApplication>
#include <QToolButton>
#include <QMessageBox>
#include <QWidgetAction>
#include <QMenuBar>
#include <QMenu>
#include <QKeyEvent>
#include <QToolBar>
#include <QToolTip>
#include <QDockWidget>
#include <QToolBar>
#include <QDesktopWidget>
#include <QTimer>
#include <QPushButton>
#include <QLabel>
#include <QStatusBar>
#include <QHBoxLayout>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QUrl>
#include <QTextDocument>

#include <mongo/logger/log_severity.h>
#include "robomongo/core/settings/SettingsManager.h"
#include "robomongo/core/settings/SshSettings.h"
#include "robomongo/core/domain/MongoServer.h"
#include "robomongo/core/domain/App.h"
#include "robomongo/core/AppRegistry.h"
#include "robomongo/core/EventBus.h"
#include "robomongo/core/utils/QtUtils.h"
#include "robomongo/core/utils/DateDisplay.h"
#include "robomongo/core/utils/Logger.h"

#include "robomongo/gui/widgets/LogWidget.h"
#include "robomongo/gui/widgets/ai/AiAssistantWidget.h"
#include "robomongo/gui/LockOverlay.h"
#include "robomongo/core/settings/SettingsManager.h"
#include "robomongo/gui/widgets/explorer/ExplorerWidget.h"
#include "robomongo/gui/widgets/explorer/ExplorerCollectionTreeItem.h"
#include "robomongo/gui/widgets/explorer/ExplorerTreeWidget.h"
#include "robomongo/gui/widgets/workarea/WorkAreaTabWidget.h"
#include "robomongo/gui/widgets/workarea/QueryWidget.h"
#include "robomongo/gui/widgets/workarea/QueryWidget.h"
#include "robomongo/gui/dialogs/ConnectionsDialog.h"
#include "robomongo/gui/dialogs/AboutDialog.h"
#include "robomongo/gui/dialogs/PreferencesDialog.h"
#include "robomongo/gui/dialogs/ExportDialog.h"
#include "robomongo/gui/dialogs/ChangeShellTimeoutDialog.h"
#include "robomongo/gui/GuiRegistry.h"
#include "robomongo/gui/AppStyle.h"

namespace
{
    void setToolBarIconSize(QToolBar *toolBar)
    {
#if defined(Q_OS_MAC)
        const int size = 20;
#else
        const int size = 24;
#endif
        toolBar->setIconSize(QSize(size, size));
    }

    void saveViewMode(Robomongo::ViewMode mode)
    {
        Robomongo::AppRegistry::instance().settingsManager()->setViewMode(mode);
        Robomongo::AppRegistry::instance().settingsManager()->save();
    }
    
    void saveAutoExpand(bool isExpand)
    {
        Robomongo::AppRegistry::instance().settingsManager()->setAutoExpand(isExpand);
        Robomongo::AppRegistry::instance().settingsManager()->save();
    }
    
    void saveAutoExec(bool isAutoExec)
    {
        Robomongo::AppRegistry::instance().settingsManager()->setAutoExec(isAutoExec);
        Robomongo::AppRegistry::instance().settingsManager()->save();
    }

    void saveMinimizeToTraySettings(bool isMinimizingToTray)
    {
        Robomongo::AppRegistry::instance().settingsManager()->setMinimizeToTray(isMinimizingToTray);
        Robomongo::AppRegistry::instance().settingsManager()->save();
    }

    void saveLineNumbers(bool showLineNumbers)
    {
        Robomongo::AppRegistry::instance().settingsManager()->setLineNumbers(showLineNumbers);
        Robomongo::AppRegistry::instance().settingsManager()->save();
    }


} 
/* End of anonymous namespace */


namespace Robomongo
{
/* -------------------------------- ConnectionMenu ---------------------------- */
    class ConnectionMenu : public QMenu
    {
    public:
        ConnectionMenu(QWidget *parent) : QMenu(parent) {}
    protected:
        virtual void keyPressEvent(QKeyEvent *event) override
        {
            if (event->key() == Qt::Key_F12) {
                hide();
            }
            else {
                QMenu::keyPressEvent(event);
            }
        }
    };

/* -------------------------------- MainWindow --------------------------------- */

    // In milliseconds
    constexpr int ONE_HOUR = 3'600'000;     // (3'600'000 msec = 60 * 60 * 1000 msec)
    constexpr int THIRTY_SECONDS = 30'000;
    constexpr int ONE_SECOND = 1'000;

    MainWindow::MainWindow()
        : BaseClass(),
        _logDock(nullptr), _aiDock(nullptr), _aiAssistant(nullptr), _lockOverlay(nullptr),
        _autoLockTimer(nullptr), _autoLockActive(false), _workArea(nullptr), _explorer(nullptr), _app(AppRegistry::instance().app()), 
        _connectionsMenu(nullptr), _connectButton(nullptr), _viewMenu(nullptr), _toolbarsMenu(nullptr), 
        _connectAction(nullptr), _openAction(nullptr), _saveAction(nullptr), _saveAsAction(nullptr),
        _refreshDatabaseSizesAction(nullptr),
        _executeAction(nullptr), _stopAction(nullptr), _orientationAction(nullptr), _execToolBar(nullptr),
#if defined(Q_OS_WIN)
        _trayIcon(nullptr),
#endif
        _allowExit(false)
     {
        QColor background = palette().window().color();
        QString controlKey = "Ctrl";

    #if defined(Q_OS_MAC)
        QString explorerColor = "#EFEFEF"; // was #CED6DF"
        controlKey = QChar(0x2318); // "Command" key aka Cauliflower
        setUnifiedTitleAndToolBarOnMac(true);
    #elif defined(Q_OS_LINUX)
        QString explorerColor = background.darker(103).name();
    #else
        QString explorerColor = background.lighter(103).name();
    #endif

        qApp->setStyleSheet(QString(
            "QWidget#queryWidget { background-color:#E7E5E4; margin: 0px; padding:0px; } \n"
            "Robomongo--ExplorerTreeWidget#explorerTree { padding: 1px 0px 0px 0px; background-color: %1; border: 0px; } \n"
            "QMainWindow::separator { background: #E7E5E4; width: 1px; } \n"
            "QMessageBox { messagebox-text-interaction-flags: 5; }"  // Make QMessageBox text selectable
        ).arg(explorerColor));
        _openAction = new QAction(GuiRegistry::instance().openIcon(), tr("&Open..."), this);
        _openAction->setToolTip(QString("Load script from the file to the currently opened shell <b>(%1 + O)</b>").arg(controlKey));
        _openAction->setShortcuts(QKeySequence::Open);
        VERIFY(connect(_openAction, SIGNAL(triggered()), this, SLOT(open())));

        _saveAction = new QAction(GuiRegistry::instance().saveIcon(), tr("&Save"), this);
        _saveAction->setShortcuts(QKeySequence::Save);
        _saveAction->setToolTip(QString("Save script of the currently opened shell to the file <b>(%1 + S)</b>").arg(controlKey));
        VERIFY(connect(_saveAction, SIGNAL(triggered()), this, SLOT(save())));

        _saveAsAction = new QAction(tr("Save &As..."), this);
        _saveAsAction->setShortcuts(QKeySequence::SaveAs);
        VERIFY(connect(_saveAsAction, SIGNAL(triggered()), this, SLOT(saveAs())));

        _refreshDatabaseSizesAction = new QAction(
            QIcon(":/robomongo/icons/database_16x16.png"),
            tr("Sizes"), this);
        _refreshDatabaseSizesAction->setToolTip(tr("Refresh database and collection sizes"));
        VERIFY(connect(_refreshDatabaseSizesAction, SIGNAL(triggered()), this, SLOT(refreshDatabaseSizes())));

        // Exit action
        QAction *exitAction = new QAction("&Exit", this);
        exitAction->setShortcuts(QKeySequence::Quit);
        VERIFY(connect(exitAction, SIGNAL(triggered()), this, SLOT(exit())));

        // Connect action
        _connectAction = new QAction("&Connect...", this);
        _connectAction->setShortcuts(QKeySequence::New);
        _connectAction->setIcon(GuiRegistry::instance().connectIcon());
        _connectAction->setIconText("Connect");
        _connectAction->setToolTip(QString("Connect to local or remote MongoDB instance <b>(%1 + N)</b>").arg(controlKey));
        VERIFY(connect(_connectAction, SIGNAL(triggered()), this, SLOT(manageConnections())));

        _connectionsMenu = new ConnectionMenu(this);
        VERIFY(connect(_connectionsMenu, SIGNAL(triggered(QAction*)), this, SLOT(connectToServer(QAction*))));
        updateConnectionsMenu();

        _connectButton = new QToolButton();
        _connectButton->setText("&Connect...");
        _connectButton->setIcon(GuiRegistry::instance().connectIcon());
        _connectButton->setFocusPolicy(Qt::NoFocus);
        _connectButton->setToolTip(QString("Connect to local or remote MongoDB instance <b>(%1 + N)</b>").arg(controlKey));
        _connectButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
        
    #if !defined(Q_OS_MAC)
        _connectButton->setMenu(_connectionsMenu);
        _connectButton->setPopupMode(QToolButton::MenuButtonPopup);
    #endif

        VERIFY(connect(_connectButton, SIGNAL(clicked()), this, SLOT(manageConnections())));

        QWidgetAction *connectButtonAction = new QWidgetAction(this);
        connectButtonAction->setDefaultWidget(_connectButton);

        // Tray icon
    #if defined(Q_OS_WIN)
        _trayIcon = new QSystemTrayIcon(GuiRegistry::instance().mainWindowIcon());
        VERIFY(connect(_trayIcon, SIGNAL(activated(QSystemTrayIcon::ActivationReason)), 
                       this, SLOT(trayActivated(QSystemTrayIcon::ActivationReason))));

        auto trayMinimizeAction = new QAction("Minimize to Tray", _trayIcon);
        VERIFY(connect(trayMinimizeAction, SIGNAL(triggered()), this, SLOT(toggleMinimize())));

        auto trayExitAction = new QAction("Exit", _trayIcon);
        VERIFY(connect(trayExitAction, SIGNAL(triggered()), this, SLOT(exit())));
       
        auto contextMenu = new QMenu();
        contextMenu->addAction(trayMinimizeAction);
        contextMenu->addSeparator();
        contextMenu->addAction(trayExitAction);

        _trayIcon->setContextMenu(contextMenu);
    #endif

        // Orientation action
        _orientationAction = new QAction("&Rotate", this);
        _orientationAction->setShortcut(Qt::Key_F10);
        _orientationAction->setIcon(GuiRegistry::instance().rotateIcon());
        _orientationAction->setToolTip("Toggle orientation of results view <b>(F10)</b>");
        VERIFY(connect(_orientationAction, SIGNAL(triggered()), this, SLOT(toggleOrientation())));

        // read view mode setting
        ViewMode viewMode = AppRegistry::instance().settingsManager()->viewMode();

        // Text mode action
        auto textModeAction = new QAction("&Text Mode", this);
        textModeAction->setShortcut(Qt::Key_F4);
        textModeAction->setIcon(GuiRegistry::instance().textHighlightedIcon());
        textModeAction->setToolTip("Show current tab in text mode, and make this mode default for all subsequent queries <b>(F4)</b>");
        textModeAction->setCheckable(true);
        textModeAction->setChecked(viewMode == Text);
        VERIFY(connect(textModeAction, SIGNAL(triggered()), this, SLOT(enterTextMode())));

        // Tree mode action
        QAction *treeModeAction = new QAction("&Tree Mode", this);
        treeModeAction->setShortcut(Qt::Key_F2);
        treeModeAction->setIcon(GuiRegistry::instance().treeHighlightedIcon());
        treeModeAction->setToolTip("Show current tab in tree mode, and make this mode default for all subsequent queries <b>(F3)</b>");
        treeModeAction->setCheckable(true);
        treeModeAction->setChecked(viewMode == Tree);
        VERIFY(connect(treeModeAction, SIGNAL(triggered()), this, SLOT(enterTreeMode())));

        // Tree mode action
        QAction *tableModeAction = new QAction("T&able Mode", this);
        tableModeAction->setShortcut(Qt::Key_F3);
        tableModeAction->setIcon(GuiRegistry::instance().tableHighlightedIcon());
        tableModeAction->setToolTip("Show current tab in table mode, and make this mode default for all subsequent queries <b>(F3)</b>");
        tableModeAction->setCheckable(true);
        tableModeAction->setChecked(viewMode == Table);
        VERIFY(connect(tableModeAction, SIGNAL(triggered()), this, SLOT(enterTableMode())));

        // Custom mode action
        QAction *customModeAction = new QAction("&Custom Mode", this);
        //customModeAction->setShortcut(Qt::Key_F2);
        customModeAction->setIcon(GuiRegistry::instance().customHighlightedIcon());
        customModeAction->setToolTip("Show current tab in custom mode if possible, and make this mode default for all subsequent queries <b>(F2)</b>");
        customModeAction->setCheckable(true);
        customModeAction->setChecked(viewMode == Custom);
        VERIFY(connect(customModeAction, SIGNAL(triggered()), this, SLOT(enterCustomMode())));

        // Execute action
        _executeAction = new QAction(this);
        _executeAction->setData("Execute");
        _executeAction->setIcon(GuiRegistry::instance().executeIcon());
        _executeAction->setShortcut(Qt::Key_F5);
        _executeAction->setToolTip(QString("Execute query for current tab. If you have some selection in query text - only selection will be executed <b>(F5 </b> or <b>%1 + Enter)</b>").arg(controlKey));
        VERIFY(connect(_executeAction, SIGNAL(triggered()), SLOT(executeScript())));

        // Stop action
        _stopAction = new QAction(this);
        _stopAction->setData("Stop");
        _stopAction->setIcon(GuiRegistry::instance().stopIcon());
        _stopAction->setShortcut(Qt::Key_F6);
        _stopAction->setToolTip("Stop execution of currently running script. <b>(F6)</b>");
        _stopAction->setDisabled(true);
        VERIFY(connect(_stopAction, SIGNAL(triggered()), SLOT(stopScript())));

        // Refresh action
        QAction *refreshAction = new QAction("Refresh", this);
        refreshAction->setIcon(qApp->style()->standardIcon(QStyle::SP_BrowserReload));
        VERIFY(connect(refreshAction, SIGNAL(triggered()), this, SLOT(refreshConnections())));


    /*** File menu ***/
        QMenu *fileMenu = menuBar()->addMenu("File");
        fileMenu->addAction(_connectAction);
        fileMenu->addSeparator();
        fileMenu->addAction(_openAction);
        fileMenu->addAction(_saveAction);
        fileMenu->addAction(_saveAsAction);
        fileMenu->addSeparator();
        fileMenu->addAction(exitAction);


    /*** View menu ***/
        _viewMenu = menuBar()->addMenu("View");
        // adds option to toggle Explorer and Logs panels
        createDatabaseExplorer();
        _toolbarsMenu = _viewMenu->addMenu(tr("Toolbars"));
        // adds Themes submenu
        createStylesMenu();


    /*** Options menu ***/

        // Result view mode lives in View (the default is set in the preferences).
        _viewMenu->addSeparator();
        _viewMenu->addAction(textModeAction);
        _viewMenu->addAction(treeModeAction);
        _viewMenu->addAction(tableModeAction);
        _viewMenu->addAction(customModeAction);

        QActionGroup *modeGroup = new QActionGroup(this);
        modeGroup->addAction(textModeAction);
        modeGroup->addAction(treeModeAction);
        modeGroup->addAction(tableModeAction);
        modeGroup->addAction(customModeAction);

        QMenu *optionsMenu = menuBar()->addMenu("Options");

        // Date display: UTC plus the time zones enabled in the preferences.
        _timeMenu = optionsMenu->addMenu(tr("Display Dates In..."));
        _timeMenuGroup = new QActionGroup(this);
        _timeMenuGroup->setExclusive(true);
        rebuildTimeZoneMenu();

        VERIFY(connect(_timeMenu, &QMenu::aboutToShow, this, [this]() {
            rebuildTimeZoneMenu();
        }));

        // Read Autocompletion Mode
        AutocompletionMode autocompletionMode = AppRegistry::instance().settingsManager()->autocompletionMode();

        // Autocompletion
        QAction *autocompletionAllAction = new QAction("All", this);
        autocompletionAllAction->setCheckable(true);
        autocompletionAllAction->setChecked(autocompletionMode == AutocompleteAll);
        VERIFY(connect(autocompletionAllAction, SIGNAL(triggered()), this, SLOT(setShellAutocompletionAll())));

        QAction *autocompletionNoCollectionNamesAction = new QAction("All (Except Collection Names)", this);
        autocompletionNoCollectionNamesAction->setCheckable(true);
        autocompletionNoCollectionNamesAction->setChecked(autocompletionMode == AutocompleteNoCollectionNames);
        VERIFY(connect(autocompletionNoCollectionNamesAction, SIGNAL(triggered()), this, SLOT(setShellAutocompletionNoCollectionNames())));

        QAction *autocompletionNoneAction = new QAction("None", this);
        autocompletionNoneAction->setCheckable(true);
        autocompletionNoneAction->setChecked(autocompletionMode == AutocompleteNone);
        VERIFY(connect(autocompletionNoneAction, SIGNAL(triggered()), this, SLOT(setShellAutocompletionNone())));

        QMenu *autocompletionMenu = optionsMenu->addMenu("Autocompletion Mode");
        autocompletionMenu->addAction(autocompletionAllAction);
        autocompletionMenu->addAction(autocompletionNoCollectionNamesAction);
        autocompletionMenu->addAction(autocompletionNoneAction);

        QActionGroup *autocompletionGroup = new QActionGroup(this);
        autocompletionGroup->addAction(autocompletionAllAction);
        autocompletionGroup->addAction(autocompletionNoCollectionNamesAction);
        autocompletionGroup->addAction(autocompletionNoneAction);

        optionsMenu->addSeparator();

        QAction *autoExpand = new QAction("Auto Expand First Document", this);
        autoExpand->setCheckable(true);
        autoExpand->setChecked(AppRegistry::instance().settingsManager()->autoExpand());
        VERIFY(connect(autoExpand, SIGNAL(triggered()), this, SLOT(toggleAutoExpand())));
        optionsMenu->addAction(autoExpand);

        QAction *showLineNumbers = new QAction("Show Line Numbers By Default", this);
        showLineNumbers->setCheckable(true);
        showLineNumbers->setChecked(AppRegistry::instance().settingsManager()->lineNumbers());
        VERIFY(connect(showLineNumbers, SIGNAL(triggered()), this, SLOT(toggleLineNumbers())));
        optionsMenu->addAction(showLineNumbers);

        QAction *autoExec = new QAction(tr("Automatically execute code in new tab"), this);
        autoExec->setCheckable(true);
        autoExec->setChecked(AppRegistry::instance().settingsManager()->autoExec());
        VERIFY(connect(autoExec, SIGNAL(triggered()), this, SLOT(toggleAutoExec())));
        optionsMenu->addAction(autoExec);

    #if defined(Q_OS_WIN)
        QAction *minimizeTray = new QAction("Close button should minimize to system tray");
        minimizeTray->setCheckable(true);
        minimizeTray->setChecked(AppRegistry::instance().settingsManager()->minimizeToTray());
        VERIFY(connect(minimizeTray, SIGNAL(triggered()), this, SLOT(toggleMinimizeToTray())));
        optionsMenu->addAction(minimizeTray);
    #endif

        auto checkUpdates = new QAction(tr("Check For Updates"), this);
        checkUpdates->setCheckable(true);
        checkUpdates->setChecked(AppRegistry::instance().settingsManager()->checkForUpdates());
        VERIFY(connect(checkUpdates, SIGNAL(triggered()), this, SLOT(toggleCheckUpdates())));
        optionsMenu->addAction(checkUpdates);

        auto changeShellTimeout = new QAction(tr("Change Shell Timeout..."), this);
        VERIFY(connect(changeShellTimeout, SIGNAL(triggered()), this, SLOT(openShellTimeoutDialog())));
        optionsMenu->addAction(changeShellTimeout);

        auto *lockNowAction = new QAction(tr("Lock now"), this);
        lockNowAction->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_L));
        lockNowAction->setStatusTip(tr("Cover the window and ask for the master password."));
        lockNowAction->setEnabled(AppRegistry::instance().settingsManager()->masterPasswordEnabled());
        VERIFY(connect(lockNowAction, SIGNAL(triggered()), this, SLOT(lockNow())));
        optionsMenu->addAction(lockNowAction);
        _lockNowAction = lockNowAction;

        QAction *preferencesAction = new QAction(tr("&Preferences..."), this);
        preferencesAction->setShortcut(QKeySequence::Preferences);
        preferencesAction->setStatusTip(tr("Open the settings (dates, encryption, AI, ...)."));
        VERIFY(connect(preferencesAction, SIGNAL(triggered()), this, SLOT(openPreferences())));
        optionsMenu->addAction(preferencesAction);


    /*** Window menu ***/
        // Full screen action
        QAction *fullScreenAction = new QAction("&Full Screen", this);
    #if !defined(Q_OS_MAC)
        fullScreenAction->setShortcut(Qt::Key_F11);
    #else
        fullScreenAction->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_F11));
    #endif
        fullScreenAction->setVisible(true);
        VERIFY(connect(fullScreenAction, SIGNAL(triggered()), this, SLOT(toggleFullScreen2())));

        // Minimize window
        QAction *minimizeAction = new QAction("&Minimize", this);
        minimizeAction->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_M));
        minimizeAction->setVisible(true);
        VERIFY(connect(minimizeAction, SIGNAL(triggered()), this, SLOT(showMinimized())));

        // Next tab
        QAction *nexttabAction = new QAction("Select Next Tab", this);
        nexttabAction->setShortcuts(QKeySequence::NextChild);
        nexttabAction->setVisible(true);
        VERIFY(connect(nexttabAction, SIGNAL(triggered()), this, SLOT(selectNextTab())));

        // Previous tab
        QAction *prevtabAction = new QAction("Select Previous Tab", this);
        prevtabAction->setShortcuts(QKeySequence::PreviousChild);
        prevtabAction->setVisible(true);
        VERIFY(connect(prevtabAction, SIGNAL(triggered()), this, SLOT(selectPrevTab())));

        // Reload action (currently a re-execute, as does not "reload" files per issue #447)
        QAction *reloadAction = new QAction("Re-execute Query in Current Tab", this);
        reloadAction->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_R));
        reloadAction->setVisible(true);
        VERIFY(connect(reloadAction, SIGNAL(triggered()), SLOT(executeScript())));

        // Duplicate tab action
        QAction *duplicateAction = new QAction("Duplicate Query in New Tab", this);
        duplicateAction->setShortcut(Qt::CTRL + Qt::SHIFT + Qt::Key_T);
        duplicateAction->setVisible(true);
        VERIFY(connect(duplicateAction, SIGNAL(triggered()), SLOT(duplicateTab())));

        // Window menu
        QMenu *windowMenu = menuBar()->addMenu("Window");
        //minimize
        windowMenu->addAction(fullScreenAction);
        windowMenu->addAction(minimizeAction);
        windowMenu->addSeparator();
        windowMenu->addAction(nexttabAction);
        windowMenu->addAction(prevtabAction);
        windowMenu->addSeparator();
        windowMenu->addAction(reloadAction);
        windowMenu->addAction(duplicateAction);
        windowMenu->addSeparator();

        auto toolbarsSettings = AppRegistry::instance().settingsManager()->toolbars();

    /*** About menu ***/

        QAction *aboutRobomongoAction = new QAction("&About robomongo...", this);
        VERIFY(connect(aboutRobomongoAction, SIGNAL(triggered()), this, SLOT(aboutRobomongo())));

        // Options menu
        QMenu *helpMenu = menuBar()->addMenu("Help");
        helpMenu->addAction(aboutRobomongoAction);

        // Toolbar
        QToolBar *connectToolBar = new QToolBar(tr("Connections Toolbar"), this);
        connectToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
        connectToolBar->addAction(connectButtonAction);
        connectToolBar->setShortcutEnabled(1, true);
        connectToolBar->setMovable(false);
        connectToolBar->setVisible(true /*toolbarsSettings["connect"].toBool()*/);
        _toolbarsMenu->addAction(connectToolBar->toggleViewAction());
        VERIFY(connect(connectToolBar->toggleViewAction(), SIGNAL(triggered(bool)), this, SLOT(onConnectToolbarVisibilityChanged(bool))));
        setToolBarIconSize(connectToolBar);
        addToolBar(connectToolBar);

        QToolBar *openSaveToolBar = new QToolBar(tr("Open/Save Toolbar"), this);
        openSaveToolBar->addAction(_openAction);
        openSaveToolBar->addAction(_saveAction);
        openSaveToolBar->setMovable(false);
        openSaveToolBar->setVisible(true /*toolbarsSettings["open_save"].toBool()*/);
        _toolbarsMenu->addAction(openSaveToolBar->toggleViewAction());
        VERIFY(connect(openSaveToolBar->toggleViewAction(), SIGNAL(triggered(bool)), this, SLOT(onOpenSaveToolbarVisibilityChanged(bool))));
        setToolBarIconSize(openSaveToolBar);
        addToolBar(openSaveToolBar);

        _execToolBar = new QToolBar(tr("Execution Toolbar"), this);
        _execToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
        _execToolBar->addAction(_executeAction);
        _execToolBar->addAction(_stopAction);
        _execToolBar->addAction(_orientationAction);
        _execToolBar->setShortcutEnabled(1, true);
        _execToolBar->setMovable(false);
        _execToolBar->setVisible(true /*toolbarsSettings["exec"].toBool()*/);
        setToolBarIconSize(_execToolBar);
        addToolBar(_execToolBar);

        QToolBar *databaseToolBar = new QToolBar(tr("Database Tools Toolbar"), this);
        databaseToolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        databaseToolBar->addAction(_refreshDatabaseSizesAction);
        databaseToolBar->setMovable(false);
        databaseToolBar->setVisible(true);
        _toolbarsMenu->addAction(databaseToolBar->toggleViewAction());
        setToolBarIconSize(databaseToolBar);
        addToolBar(databaseToolBar);

        _updateLabel = new QLabel;
        _updateLabel->setWordWrap(true);
        _updateLabel->setOpenExternalLinks(true);
        _updateLabel->setTextFormat(Qt::TextFormat::RichText);
        _updateLabel->setIndent(_updateLabel->fontMetrics().width("T"));

        _closeButton = new QPushButton;
        _closeButton->setIcon(QIcon(":/robomongo/icons/close_hover_16x16.png"));
        _closeButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Minimum);
        _closeButton->setMouseTracking(true);
        _closeButton->setAttribute(Qt::WA_Hover);
        _closeButton->installEventFilter(this);
        VERIFY(connect(_closeButton, SIGNAL(clicked()), this, SLOT(on_closeButton_clicked())));

        auto updateBarLay = new QHBoxLayout;
        updateBarLay->addWidget(_updateLabel);
        updateBarLay->addWidget(_closeButton, Qt::AlignRight);
        updateBarLay->setSpacing(0);
        updateBarLay->setMargin(0);

        auto updateBarWid = new QWidget;
        updateBarWid->setLayout(updateBarLay);

        _updateBar = new QToolBar("Updates Toolbar");
        _updateBar->addWidget(updateBarWid);
        _updateBar->setStyleSheet("background-color: #b3e0ff; border: none;");  // blue
        addToolBarBreak();
        addToolBar(_updateBar);
        _updateBar->setHidden(true);
        _updateBar->setMovable(false);

        _toolbarsMenu->addAction(_execToolBar->toggleViewAction());
        VERIFY(connect(_execToolBar->toggleViewAction(), SIGNAL(triggered(bool)), 
                       this, SLOT(onExecToolbarVisibilityChanged(bool))));

        createTabs();
        createStatusBar();
        setWindowTitle("robomongo - " + QString(PROJECT_VERSION));
        setWindowIcon(GuiRegistry::instance().mainWindowIcon());

        // The startup connections dialog is not scheduled here: main() opens it
        // once the EULA / import / master-password steps are done, so it can never
        // appear on top of those dialogs.       
        updateMenus();
        _updateMenusAtStart = false;

        AppRegistry::instance().bus()->subscribe(this, ConnectionFailedEvent::Type);
        AppRegistry::instance().bus()->subscribe(this, ScriptExecutedEvent::Type);
        AppRegistry::instance().bus()->subscribe(this, ScriptExecutingEvent::Type);
        AppRegistry::instance().bus()->subscribe(this, QueryWidgetUpdatedEvent::Type);
        AppRegistry::instance().bus()->subscribe(this, OperationFailedEvent::Type);

        restoreWindowSettings();

        // Catch application windows focus changes
        VERIFY(connect(qApp, SIGNAL(focusChanged(QWidget*, QWidget*)), this, SLOT(on_focusChanged())));

        _networkAccessManager = new QNetworkAccessManager;
        VERIFY(connect(_networkAccessManager, SIGNAL(finished(QNetworkReply*)),
               this, SLOT(on_networkReply(QNetworkReply*))));

        setUnifiedTitleAndToolBarOnMac(false); // https://bugreports.qt.io/browse/QTBUG-68946

        if (qgetenv("ROBO_DEBUG_HOVER") == "1") {
            QTimer::singleShot(1200, this, [this]() {
                for (auto *c : AppRegistry::instance().settingsManager()->connections()) {
                    if (c->getFullAddress().rfind("localhost", 0) == 0) {
                        Robomongo::AppRegistry::instance().app()->openServer(c,
                            Robomongo::ConnectionPrimary);
                        break;
                    }
                }
            });
            QTimer::singleShot(5000, this, [this]() {
                for (auto *c : AppRegistry::instance().settingsManager()->connections()) {
                    if (c->getFullAddress().rfind("localhost", 0) == 0) {
                        if (auto *app = Robomongo::AppRegistry::instance().app()) {
                            auto const &servers = app->getServers();
                            if (!servers.empty()) {
                                auto *db = servers.front()->findDatabaseByName("config");
                                if (db) app->openShell(db,
                                    QStringLiteral("db.getCollection('ct_zip').find({})"), true);
                            }
                        }
                        break;
                    }
                }
            });
            QTimer::singleShot(9000, this, [this]() {
                // Poner el cursor sobre la primera pestaña y capturar con hover.
                auto *tabs = findChild<QTabWidget *>();
                if (tabs) {
                    QRect const r = tabs->tabBar()->tabRect(0);
                    QCursor::setPos(tabs->tabBar()->mapToGlobal(r.center()));
                    QCoreApplication::processEvents();
                    QTimer::singleShot(400, this, [this, tabs]() {
                        QCursor::setPos(tabs->tabBar()->mapToGlobal(
                            tabs->tabBar()->tabRect(0).center()));
                        QCoreApplication::processEvents();
                        grab().save(QStringLiteral("/tmp/hover_tab.png"));
                        qApp->quit();
                    });
                } else {
                    qDebug("DBGHOVER no tabs");
                    qApp->quit();
                }
            });
        }






    }

    void MainWindow::createStylesMenu()
    {
        _viewMenu->addSeparator();
         QMenu *styles = _viewMenu->addMenu("Theme");
         QStringList supportedStyles = AppStyleUtils::getSupportedStyles();
         QActionGroup *styleGroup = new QActionGroup(this);
         VERIFY(connect(styleGroup, SIGNAL(triggered(QAction *)), this, SLOT(changeStyle(QAction *))));
         const QString &currentStyle = AppRegistry::instance().settingsManager()->currentStyle();
         for (QStringList::const_iterator it = supportedStyles.begin(); it != supportedStyles.end(); ++it) {
             const QString &style = *it;
             QAction *styleAction = new QAction(style, this);
             styleAction->setCheckable(true);
             styleAction->setChecked(style == currentStyle);
             styleGroup->addAction(styleAction);
             styles->addAction(styleAction);             
         }
    }

    void MainWindow::createStatusBar()
    {
        QColor windowColor = palette().window().color();
        QColor buttonBgColor = windowColor.lighter(105);
        QColor buttonBorderBgColor = windowColor.darker(112);
        QColor buttonPressedColor = windowColor.darker(102);

        QToolButton *log = new QToolButton(this);
        log->setText("Logs");
        log->setCheckable(true);
        log->setDefaultAction(_logDock->toggleViewAction());
        log->setStyleSheet(QString(
            "QToolButton {"
            "   background-color: %1;"
            "   border-style: outset;"
            "   border-width: 1px;"
            "   border-radius: 4px;"
            "   border-color: %2;"
            "   padding: 1px 10px 1px 10px;"
            "} \n"
            ""
            "QToolButton:checked, QToolButton:pressed {"
            "   background-color: %3;"
            "   border-style: inset;"
            "}")
            .arg(buttonBgColor.name())
            .arg(buttonBorderBgColor.name())
            .arg(buttonPressedColor.name()));

        statusBar()->insertWidget(0, log);

        statusBar()->setStyleSheet("QStatusBar::item { border: 0px solid black };");
    }

    void MainWindow::changeStyle(QAction *ac)
    {
        const QString &text = ac->text();
        AppStyleUtils::applyStyle(text);
        AppRegistry::instance().settingsManager()->setCurrentStyle(text);
        AppRegistry::instance().settingsManager()->save();
    }

    void MainWindow::exit()
    {
        _allowExit = true;
        close();
    }

    void MainWindow::restoreWindowSettings()
    {
        QSettings settings("3T", "Robomongo");

        // Always start maximized. The saved geometry is still restored first so
        // that un-maximizing (or minimizing and restoring) returns to a sane size.
        if (settings.contains("MainWindow/geometry")) {
            restoreGeometry(settings.value("MainWindow/geometry").toByteArray());
        } else {
            QRect screenGeometry = QApplication::desktop()->availableGeometry();
            int horizontalMargin = static_cast<int>(screenGeometry.width() * 0.1);
            int verticalMargin = static_cast<int>(screenGeometry.height() * 0.1);
            int _width = screenGeometry.width() - horizontalMargin;
            int _height = screenGeometry.height() - verticalMargin;
            resize(QSize(_width, _height));

            int x = (screenGeometry.width() - width()) / 2;
            int y = (screenGeometry.height() - height()) / 2;
            move(x, y);
        }
    }

    void MainWindow::saveWindowSettings() const
    {
        QSettings settings("3T", "Robomongo");
        settings.setValue("MainWindow/geometry", saveGeometry());
    }

    void MainWindow::adjustUpdatesBarHeight()
    {
        if (!AppRegistry::instance().settingsManager()->checkForUpdates() || !_updateBar->isVisible())
            return;

        QTextDocument doc;
        doc.setHtml(_updateLabel->text());
        int const strWidth = _updateLabel->fontMetrics().width(doc.toPlainText());
        int const lineHeight = _updateLabel->fontMetrics().height();
        int const widthForUpdateStr = width() - _closeButton->width();

        if (0 == widthForUpdateStr)
            return;

#ifdef __APPLE__
        _updateLabel->setFixedHeight((strWidth / widthForUpdateStr + 1) * lineHeight * 1.3);
#else
        _updateLabel->setFixedHeight((strWidth / widthForUpdateStr + 1) * lineHeight);
#endif
    }

    void MainWindow::open()
    {
        QueryWidget *wid = _workArea->currentQueryWidget();
        if (wid) {
            wid->openFile();
        }
        else {  // todo: currently this case not handled properly, since "Open" button is 
                // disabled when no tabs exist
            auto connectionsCopy = AppRegistry::instance().settingsManager()->connections();
            if (connectionsCopy.size() == 1) {
                ScriptInfo inf = ScriptInfo(QString());
                if (inf.loadFromFile()) {
                    // todo: for now do not open new shell
                    _app->openShell(nullptr, connectionsCopy.at(0), inf);
                }
            }
        }
    }

    void MainWindow::save()
    {
        QueryWidget *wid = _workArea->currentQueryWidget();
        if (wid) {
            wid->saveToFile();
        }
    }

    void MainWindow::saveAs()
    {
        QueryWidget *wid = _workArea->currentQueryWidget();
        if (wid) {
            wid->savebToFileAs();
        }
    }

    void MainWindow::updateConnectionsMenu()
    {
        _connectionsMenu->clear();

        SettingsManager *settings = AppRegistry::instance().settingsManager();
        SettingsManager::ConnectionSettingsContainerType const connections =
            SettingsManager::connectionsInTreeOrder();

        bool hasFavorites = false;
        for (auto *connection : connections) {
            if (connection->favorite()) {
                hasFavorites = true;
                break;
            }
        }

        int number = 1;
        for (auto *connection : connections) {
            // With favorites configured, the toolbar list shows only those.
            if (hasFavorites && !connection->favorite())
                continue;

            QString const path = SettingsManager::groupPath(connection->groupUuid());
            QString const name = QtUtils::toQString(connection->getReadableName());
            QString const label = path.isEmpty()
                ? name : path + QStringLiteral(" > ") + name;

            QAction *action = new QAction(label, this);
            action->setData(QVariant::fromValue(connection));
            action->setIcon(connection->favorite()
                ? GuiRegistry::instance().favoriteIcon()
                : (connection->isReplicaSet() ? GuiRegistry::instance().replicaSetIcon()
                                              : GuiRegistry::instance().serverIcon()));
            action->setToolTip(QString("%1\n%2")
                .arg(label, QtUtils::toQString(connection->getFullAddress())));

            if (number <= 9 && !settings->disableConnectionShortcuts()) {
                action->setShortcut(QKeySequence(QString("Alt+").append(QString::number(number))));
            }

            _connectionsMenu->addAction(action);
            ++number;
        }

        if (number > 1)
            _connectionsMenu->addSeparator();

        // Connect action
        QAction *connectAction = new QAction("&Manage Connections...", this);
        connectAction->setIcon(GuiRegistry::instance().connectIcon());
        connectAction->setToolTip("Connect to MongoDB");
        VERIFY(connect(connectAction, SIGNAL(triggered()), this, SLOT(manageConnections())));

        _connectionsMenu->addAction(connectAction);
    }

    void MainWindow::showQueryWidgetProgressBar() const
    {
        if (QueryWidget *widget = _workArea->currentQueryWidget())
            widget->showProgress();
    }

    void MainWindow::hideQueryWidgetProgressBar() const
    {
        if (QueryWidget *widget = _workArea->currentQueryWidget())
            widget->hideProgress();
    }
    
    void MainWindow::manageConnections()
    {
        // The startup dialog opens modally over the main window; make sure the
        // window behind it is already maximized. Qt re-applies the restored
        // geometry on the first show, so maximizing earlier is not enough.
        if (!isMaximized())
            showMaximized();

    #if defined(Q_OS_WIN)
        _trayIcon->hide(); // hide the tray icon so the main window can't be hidden behind the connections dialog
    #endif

        static bool checkForImported = true;
        ConnectionsDialog dialog(AppRegistry::instance().settingsManager(), checkForImported, this);
        int result = dialog.exec();
        checkForImported = false;

        // save settings and update connection menu
        AppRegistry::instance().settingsManager()->save();
        updateConnectionsMenu();

        // The startup connections dialog is modal and cancels a pending
        // showMaximized() request, so maximize once it has been dismissed.
        if (!_startupMaximizeApplied) {
            _startupMaximizeApplied = true;
            showMaximized();
        }

        if (result == QDialog::Accepted) {
            ConnectionSettings *selected = dialog.selectedConnection();

            selected->sshSettings()->setLogLevel(1);
            if (QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ShiftModifier)) {
                // Enable debug level of logging for SSH
                if (selected->sshSettings()->enabled()) {
                    selected->sshSettings()->setLogLevel(100);
                }

                // Show log pannel
                toggleLogs(true);
            }

            try {
                _app->openServer(selected, ConnectionPrimary);
            } catch(const std::exception &) {
                QString message = QString("Cannot connect to MongoDB (%1)").arg(QtUtils::toQString(selected->getFullAddress()));
                QMessageBox::information(this, "Error", message);
            }
        }

    #if defined(Q_OS_WIN)
        _trayIcon->show(); // show the tray icon once the connections dialog is gone
    #endif

        // on linux focus is lost - we need to activate main window back
        activateWindow();
    }

    void MainWindow::toggleOrientation()
    {
        QueryWidget *widget = _workArea->currentQueryWidget();
        if (!widget)
            return;

        widget->toggleOrientation();
    }

    void MainWindow::enterTextMode()
    {
        saveViewMode(Text);
        QueryWidget *widget = _workArea->currentQueryWidget();
        if (!widget)
            return;

        widget->enterTextMode();
    }

    void MainWindow::enterTreeMode()
    {
        saveViewMode(Tree);
        QueryWidget *widget = _workArea->currentQueryWidget();
        if (!widget)
            return;

        widget->enterTreeMode();
    }

    void MainWindow::enterTableMode()
    {
        saveViewMode(Table);
        QueryWidget *widget = _workArea->currentQueryWidget();
        if (!widget)
            return;

        widget->enterTableMode();
    }

    void MainWindow::enterCustomMode()
    {
        saveViewMode(Custom);
        QueryWidget *widget = _workArea->currentQueryWidget();
        if (!widget)
            return;

        widget->enterCustomMode();
    }

    void MainWindow::toggleAutoExpand()
    {
        QAction *send = qobject_cast<QAction*>(sender());
        saveAutoExpand(send->isChecked());
    }
    
    void MainWindow::toggleAutoExec()
    {
        QAction *send = qobject_cast<QAction*>(sender());
        saveAutoExec(send->isChecked());
    }

    void MainWindow::toggleCheckUpdates()
    {
        auto action = qobject_cast<QAction*>(sender());
        AppRegistry::instance().settingsManager()->setCheckForUpdates(action->isChecked());
        AppRegistry::instance().settingsManager()->save();
        QTimer::singleShot(ONE_SECOND, this, SLOT(checkUpdates()));
    }

    void MainWindow::openShellTimeoutDialog()
    {
        changeShellTimeoutDialog();
    }

    void MainWindow::toggleLineNumbers()
    {
        QAction *send = qobject_cast<QAction*>(sender());
        saveLineNumbers(send->isChecked());
    }
    
    void MainWindow::executeScript()
    {
        QueryWidget *widget = _workArea->currentQueryWidget();
        if (!widget)
            return;

        widget->execute();
    }

    void MainWindow::stopScript()
    {
        QueryWidget *widget = _workArea->currentQueryWidget();
        if (!widget)
            return;

        widget->stop();
    }

    void MainWindow::toggleFullScreen2()
    {
        if (windowState() == Qt::WindowFullScreen)
            showNormal();
        else
            showFullScreen();
    }

    void MainWindow::selectNextTab()
    {
        _workArea->nextTab();
    }

    void MainWindow::selectPrevTab()
    {
        _workArea->previousTab();
    }

    void MainWindow::duplicateTab()
    {
        QueryWidget *widget = _workArea->currentQueryWidget();
        if (!widget)
            return;

        widget->duplicate();
    }

    void MainWindow::refreshConnections()
    {
        QToolTip::showText(QPoint(0, 0),
        QString("Refresh not working yet... : <br/>  <b>Ctrl+D</b> : push Button"));
    }

    void MainWindow::refreshDatabaseSizes()
    {
        if (_explorer)
            _explorer->refreshStorageStats();
    }

    void MainWindow::aboutRobomongo()
    {
        AboutDialog dlg(this);
        dlg.exec();
    }

    void MainWindow::openPreferences()
    {
        PreferencesDialog dlg(this);
        int const result = dlg.exec();

        if (_aiAssistant)
            _aiAssistant->reloadSettings();

        // The preferences may have changed the enabled zones / selected zone.
        applyTimeZone(AppRegistry::instance().settingsManager()->timeZone() == Utc
                          ? QString()
                          : AppRegistry::instance().settingsManager()->timeZoneId());

    }


    void MainWindow::setDefaultUuidEncoding()
    {
        AppRegistry::instance().settingsManager()->setUuidEncoding(DefaultEncoding);
        AppRegistry::instance().settingsManager()->save();
    }

    void MainWindow::setJavaUuidEncoding()
    {
        AppRegistry::instance().settingsManager()->setUuidEncoding(JavaLegacy);
        AppRegistry::instance().settingsManager()->save();
    }

    void MainWindow::setCSharpUuidEncoding()
    {
        AppRegistry::instance().settingsManager()->setUuidEncoding(CSharpLegacy);
        AppRegistry::instance().settingsManager()->save();
    }

    void MainWindow::setPythonUuidEncoding()
    {
        AppRegistry::instance().settingsManager()->setUuidEncoding(PythonLegacy);
        AppRegistry::instance().settingsManager()->save();
    }

    void MainWindow::setShellAutocompletionAll()
    {
        AppRegistry::instance().settingsManager()->setAutocompletionMode(AutocompleteAll);
        AppRegistry::instance().settingsManager()->save();
    }

    void MainWindow::setShellAutocompletionNoCollectionNames()
    {
        AppRegistry::instance().settingsManager()->setAutocompletionMode(AutocompleteNoCollectionNames);
        AppRegistry::instance().settingsManager()->save();
    }

    void MainWindow::setShellAutocompletionNone()
    {
        AppRegistry::instance().settingsManager()->setAutocompletionMode(AutocompleteNone);
        AppRegistry::instance().settingsManager()->save();
    }

    void MainWindow::rebuildTimeZoneMenu()
    {
        if (!_timeMenu)
            return;

        _timeMenu->clear();
        for (auto *action : _timeMenuGroup->actions()) {
            _timeMenuGroup->removeAction(action);
            action->deleteLater();
        }

        SettingsManager const *settings = AppRegistry::instance().settingsManager();
        bool const utcSelected = settings->timeZone() == Utc;

        auto *utcAction = new QAction(tr("UTC"), _timeMenu);
        utcAction->setCheckable(true);
        utcAction->setChecked(utcSelected);
        VERIFY(connect(utcAction, &QAction::triggered, this, [this]() { applyTimeZone(QString()); }));
        _timeMenuGroup->addAction(utcAction);
        _timeMenu->addAction(utcAction);

        QStringList const zones = settings->timeZoneOptions();
        if (!zones.isEmpty())
            _timeMenu->addSeparator();

        for (auto const &zoneId : zones) {
            auto *action = new QAction(zoneId, _timeMenu);
            action->setCheckable(true);
            action->setChecked(!utcSelected && settings->timeZoneId() == zoneId);
            VERIFY(connect(action, &QAction::triggered, this, [this, zoneId]() {
                applyTimeZone(zoneId);
            }));
            _timeMenuGroup->addAction(action);
            _timeMenu->addAction(action);
        }
    }

    void MainWindow::applyTimeZone(const QString &zoneId)
    {
        SettingsManager *settings = AppRegistry::instance().settingsManager();

        if (zoneId.isEmpty()) {
            settings->setTimeZone(Utc);
            DateDisplay::setZoneId(QString());
        } else {
            settings->setTimeZone(LocalTime);
            settings->setTimeZoneId(zoneId);
            DateDisplay::setZoneId(zoneId);
        }

        settings->save();
    }

    void MainWindow::setUtcTimeZone()
    {
        applyTimeZone(QString());
    }

    void MainWindow::setLocalTimeZone()
    {
        applyTimeZone(AppRegistry::instance().settingsManager()->timeZoneId());
    }

    void MainWindow::setDisableConnectionShortcuts()
    {
        QAction *send = qobject_cast<QAction*>(sender());
        AppRegistry::instance().settingsManager()->setDisableConnectionShortcuts(send->isChecked());
        AppRegistry::instance().settingsManager()->save();
        updateConnectionsMenu();
    }

    void MainWindow::toggleLogs(bool show)
    {
        _logDock->setVisible(show);
    }

    void MainWindow::connectToServer(QAction *connectionAction)
    {
        QVariant data = connectionAction->data();
        ConnectionSettings *ptr = data.value<ConnectionSettings *>();
        try {
            _app->openServer(ptr, ConnectionPrimary);
        }
        catch(const std::exception &) {
            QString message = QString("Cannot connect to the MongoDB at %1.")
                .arg(QtUtils::toQString(ptr->getFullAddress()));
            QMessageBox::information(this, "Error", message);
        }
    }

    void MainWindow::handle(ConnectionFailedEvent *event)
    {
        // Handle only Primary connections
        if (event->connectionType != ConnectionPrimary)
            return;

        // Very temporary solution to prevent multiple connection error messages
        // from both SshTunnelWorker and MongoWorker
        static int lastServerHandle = -1;
        if (event->serverHandle <= lastServerHandle)
            return;

        lastServerHandle = event->serverHandle;
        QMessageBox::critical(this, "Error", QtUtils::toQString(event->message));
    }

    void MainWindow::handle(ScriptExecutingEvent *)
    {
        _stopAction->setDisabled(false);
        _executeAction->setDisabled(true);
    }

    void MainWindow::handle(ScriptExecutedEvent *)
    {
        _stopAction->setDisabled(true);
        _executeAction->setDisabled(false);
    }

    void MainWindow::handle(OperationFailedEvent *event)
    {
        std::stringstream ss;
        ss << event->userFriendlyErrorMessage << std::endl << std::endl
            << "Error:" << std::endl << event->technicalErrorMessage;

        QMessageBox::critical(NULL, "Operation failed", QtUtils::toQString(ss.str()));
    }

    void MainWindow::keyPressEvent(QKeyEvent *event)
    {
        if (event->key() == Qt::Key_F12) {
            _connectButton->showMenu();
            return;
        }

        BaseClass::keyPressEvent(event);
    }

    void MainWindow::closeEvent(QCloseEvent *event)
    {
        AppRegistry::instance().settingsManager()->setProgramExitedNormally(true);
        AppRegistry::instance().settingsManager()->save();
        saveWindowSettings();
    #if defined(Q_OS_WIN)
        if (AppRegistry::instance().settingsManager()->minimizeToTray() && !_allowExit) {
            event->ignore();
            hide(); // hide the window because it can be reopened with the tray icon
        }
        else {
            if (_trayIcon->isVisible())
                _trayIcon->hide();

            QMainWindow::closeEvent(event);
        }
    #else
        QMainWindow::closeEvent(event);
    #endif
    }

    void MainWindow::hideEvent(QHideEvent *event)
    {
#if defined(Q_OS_WIN)
        if (_trayIcon->contextMenu()->actions().size() > 0 && isHidden()) {
            _trayIcon->contextMenu()->actions().at(0)->setText("Show robomongo");
        }
#endif
    }
    
    void MainWindow::showEvent(QShowEvent *event)
    {
#if defined(Q_OS_WIN)
        if (_trayIcon->contextMenu()->actions().size() > 0) {
            _trayIcon->contextMenu()->actions().at(0)->setText("Minimize to Tray");
        }
#endif
    }

    bool MainWindow::eventFilter(QObject *target, QEvent *event)
    {
        // Any keyboard/mouse activity in the app restarts the auto-lock timer.
        if (_autoLockActive && _autoLockTimer && !(_lockOverlay && _lockOverlay->isVisible())) {
            switch (event->type()) {
                case QEvent::KeyPress:
                case QEvent::MouseButtonPress:
                case QEvent::MouseButtonDblClick:
                case QEvent::MouseMove:
                case QEvent::Wheel: {
                    int const minutes =
                        AppRegistry::instance().settingsManager()->autoLockMinutes();
                    if (minutes > 0)
                        _autoLockTimer->start(minutes * 60 * 1000);
                    break;
                }
                default:
                    break;
            }
        }

        auto closeUpdatesBarButton = qobject_cast<QPushButton*>(target);
        if (!closeUpdatesBarButton)
            return false;

        if (event->type() == QEvent::HoverEnter) {
            closeUpdatesBarButton->setIcon(QIcon(":/robomongo/icons/close_hover_16x16_original.png"));
            return true;
        }
        else  if (event->type() == QEvent::HoverLeave) {
            closeUpdatesBarButton->setIcon(QIcon(":/robomongo/icons/close_hover_16x16.png"));
            return true;
        }

        return QWidget::eventFilter(target, event);
    }

    void MainWindow::resizeEvent(QResizeEvent* event)
    {
        QMainWindow::resizeEvent(event);
        adjustUpdatesBarHeight();
    }

    void MainWindow::handle(QueryWidgetUpdatedEvent *event)
    {
        _orientationAction->setEnabled(event->numOfResults() > 1);
    }

    void MainWindow::createDatabaseExplorer()
    {
        _explorer = new ExplorerWidget(this);
        AppRegistry::instance().bus()->subscribe(_explorer, ConnectingEvent::Type);
        AppRegistry::instance().bus()->subscribe(_explorer, ConnectionFailedEvent::Type);
        AppRegistry::instance().bus()->subscribe(_explorer, ConnectionEstablishedEvent::Type);

        QDockWidget *explorerDock = new QDockWidget(tr("Database Explorer"));
        explorerDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
        explorerDock->setWidget(_explorer);
        explorerDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);

        QWidget *titleWidget = new QWidget(this);         // this lines simply remove
        explorerDock->setTitleBarWidget(titleWidget);     // title bar widget.
        explorerDock->setVisible(true);

        // Prior to v0.9 it was:
        // explorerDock->setVisible(AppRegistry::instance().settingsManager()->toolbars()["explorer"].toBool());
        
        QAction *actionExp = explorerDock->toggleViewAction();
        // Adjust any parameter you want.  
        actionExp->setText(QString("&Explorer"));
        actionExp->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_E));  
        actionExp->setStatusTip(QString("Press to show/hide Database Explorer panel."));
        actionExp->setChecked(explorerDock->isVisible());
        VERIFY(connect(actionExp, SIGNAL(triggered(bool)), this, SLOT(onExplorerVisibilityChanged(bool))));
        // Install action in the menu.  
        _viewMenu->addAction(actionExp);

        addDockWidget(Qt::LeftDockWidgetArea, explorerDock);

        // AI assistant dock: right side, toggled by a vertical button that sits
        // on the right edge, right below the main toolbar.
        _aiAssistant = new AiAssistantWidget(this);
        _aiDock = new QDockWidget(tr("AI Assistant"));
        _aiDock->setObjectName(QStringLiteral("aiAssistantDock"));
        _aiDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
        _aiDock->setWidget(_aiAssistant);
        _aiDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
        _aiDock->setMinimumWidth(340);

        // Robot face, set on the action so the vertical button (which uses
        // setDefaultAction) and the menu entry both show it.
        QIcon aiIcon;
        aiIcon.addFile(QStringLiteral(":/robomongo/icons/smart_toy_24.png"), QSize(24, 24));
        aiIcon.addFile(QStringLiteral(":/robomongo/icons/smart_toy_48.png"), QSize(48, 48));
        aiIcon.addFile(QStringLiteral(":/robomongo/icons/smart_toy_96.png"), QSize(96, 96));

        QAction *aiAction = _aiDock->toggleViewAction();
        aiAction->setIcon(aiIcon);
        aiAction->setText(QString("&AI Assistant"));
        aiAction->setShortcut(QKeySequence(Qt::CTRL + Qt::ALT + Qt::Key_A));
        aiAction->setStatusTip(QString("Show/hide the AI Assistant panel."));
        _viewMenu->addAction(aiAction);

        addDockWidget(Qt::RightDockWidgetArea, _aiDock);

        // Vertical toggle on the right edge, below the toolbar. Qt does not rotate
        // button text, so the label is stacked one character per line.
        auto *aiBar = new QToolBar(tr("AI Assistant"), this);
        aiBar->setObjectName(QStringLiteral("aiAssistantBar"));
        aiBar->setMovable(false);
        aiBar->setFloatable(false);
        aiBar->setAllowedAreas(Qt::RightToolBarArea);

        auto *aiToggle = new QToolButton(aiBar);
        aiToggle->setObjectName(QStringLiteral("aiAssistantToggle"));
        aiToggle->setToolTip(tr("Show/hide the AI Assistant panel"));

        // Reuses the icon created above (shared with the menu action).
        aiToggle->setIcon(aiIcon);
        aiToggle->setIconSize(QSize(24, 24));
        aiToggle->setToolButtonStyle(Qt::ToolButtonIconOnly);

        aiToggle->setCheckable(true);
        aiToggle->setChecked(_aiDock->isVisible());
        aiToggle->setFocusPolicy(Qt::NoFocus);
        aiToggle->setStyleSheet(QStringLiteral(
            "QToolButton { padding: 2px; border-radius: 3px; }"
            "QToolButton:checked { background: palette(midlight); }"));

        aiBar->addWidget(aiToggle);
        addToolBar(Qt::RightToolBarArea, aiBar);

        VERIFY(connect(aiToggle, &QToolButton::toggled, this, [this](bool visible) {
            if (!_aiDock)
                return;

            _aiDock->setVisible(visible);
            if (visible)
                _aiDock->raise();
        }));

        VERIFY(connect(aiAction, &QAction::toggled, aiToggle, &QToolButton::setChecked));

        // Siempre oculto al iniciar: se abre con el botón del robot, el menú o el atajo.
        _aiDock->hide();



        LogWidget *log = new LogWidget(this);        
        VERIFY(connect(&Logger::instance(), SIGNAL(printed(const QString&, mongo::logger::LogSeverity)), 
            log, SLOT(addMessage(const QString&, mongo::logger::LogSeverity))));
        _logDock = new QDockWidget(tr("Logs"));
        _logDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea | Qt::TopDockWidgetArea);
        _logDock->setWidget(log);
        _logDock->setFeatures(QDockWidget::DockWidgetClosable);
        _logDock->setVisible(false);

        QAction *action = _logDock->toggleViewAction();
        action->setText(QString("&Logs"));
        action->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_L));  
        //action->setStatusTip(QString("Press to show/hide Logs panel."));  //commented for now because this message hides Logs button in status bar :)
        action->setChecked(_logDock->isVisible());
        // Install action in the menu.
        _viewMenu->addAction(action);
        
        addDockWidget(Qt::BottomDockWidgetArea, _logDock);
    }

    void MainWindow::openStartupConnections()
    {
        // Small delay so the window manager finishes maximizing first.
        QTimer::singleShot(250, this, SLOT(manageConnections()));
    }

    void MainWindow::startAutoLockTimer()
    {
        SettingsManager *settings = AppRegistry::instance().settingsManager();

        if (!settings->masterPasswordEnabled() || settings->autoLockMinutes() <= 0) {
            if (_autoLockTimer)
                _autoLockTimer->stop();
            _autoLockActive = false;
            return;
        }

        if (!_autoLockTimer) {
            _autoLockTimer = new QTimer(this);
            _autoLockTimer->setSingleShot(true);
            VERIFY(connect(_autoLockTimer, SIGNAL(timeout()), this, SLOT(lockNow())));
            qApp->installEventFilter(this);
        }

        _autoLockActive = true;
        _autoLockTimer->start(settings->autoLockMinutes() * 60 * 1000);
    }

    void MainWindow::lockNow()
    {
        SettingsManager *settings = AppRegistry::instance().settingsManager();
        if (!settings->masterPasswordEnabled())
            return;

        // Never interrupt a modal dialog; try again later.
        if (QApplication::activeModalWidget())
            return;

        if (!_lockOverlay) {
            _lockOverlay = new LockOverlay(this);
            VERIFY(connect(_lockOverlay, SIGNAL(unlocked()), this, SLOT(startAutoLockTimer())));
        }

        _lockOverlay->activate();
    }

    void MainWindow::updateMenus()
    {
        if (!_workArea)
            return;

        bool isEnable = false;
        if (_updateMenusAtStart)
            isEnable = false;
        else {
            if (_workArea->count() == 0)
                isEnable = false;
            else
                isEnable = true;
        }

        _execToolBar->setEnabled(isEnable);
        _openAction->setEnabled(isEnable);
        _saveAction->setEnabled(isEnable);
        _saveAsAction->setEnabled(isEnable);
    }

    void MainWindow::createTabs()
    {
        _workArea = new WorkAreaTabWidget(this);
        AppRegistry::instance().bus()->subscribe(_workArea, OpeningShellEvent::Type);
        VERIFY(connect(_workArea, SIGNAL(currentChanged(int)), this, SLOT(updateMenus())));
        VERIFY(connect(_workArea, SIGNAL(currentChanged(int)), this, SLOT(on_tabChange())));

        QHBoxLayout *hlayout = new QHBoxLayout;
        hlayout->setContentsMargins(0, 3, 0, 0);
        hlayout->addWidget(_workArea);
        QWidget *window = new QWidget;
        window->setLayout(hlayout);

        setCentralWidget(window);
    }
    
    void MainWindow::onConnectToolbarVisibilityChanged(bool isVisible)
    {
        AppRegistry::instance().settingsManager()->setToolbarSettings("connect", isVisible);
        AppRegistry::instance().settingsManager()->save();
    }
    
    void MainWindow::onOpenSaveToolbarVisibilityChanged(bool isVisible)
    {
        AppRegistry::instance().settingsManager()->setToolbarSettings("open_save", isVisible);
        AppRegistry::instance().settingsManager()->save();
    }
    
    void MainWindow::onExecToolbarVisibilityChanged(bool isVisible)
    {
        AppRegistry::instance().settingsManager()->setToolbarSettings("exec", isVisible);
        AppRegistry::instance().settingsManager()->save();
    }
    
    void MainWindow::onExplorerVisibilityChanged(bool isVisible) 
    {
        AppRegistry::instance().settingsManager()->setToolbarSettings("explorer", isVisible);
        AppRegistry::instance().settingsManager()->save();
    }

    void MainWindow::on_tabChange()
    {
        auto activeTab = dynamic_cast<QueryWidget*>(_workArea->currentWidget());
        if (activeTab) {
            activeTab->bringDockToFront();
        }
    }

    void MainWindow::toggleMinimize()
    {
        if (isHidden()) {
            show();
        }
        else {
            hide();
        }
    }

    void MainWindow::trayActivated(QSystemTrayIcon::ActivationReason reason)
    {
        if (QSystemTrayIcon::DoubleClick == reason && isHidden()) {
            show();
        }
    }

    void MainWindow::toggleMinimizeToTray()
    {
        QAction *send = qobject_cast<QAction*>(sender());
        saveMinimizeToTraySettings(send->isChecked());
    }

    void MainWindow::on_focusChanged()
    {
        // If focus is on floating output window, make it's parent (which is a QueryWidget tab) as active tab
        auto const activeDock = dynamic_cast<QueryWidget::CustomDockWidget*>(qApp->activeWindow());
        if (activeDock) {
            _workArea->setCurrentWidget(activeDock->getParentQueryWidget());
        }
    }

    void MainWindow::on_networkReply(QNetworkReply* reply)
    {
        QString str(QUrl::fromPercentEncoding(reply->readAll()));	

        if (str.contains("NO-UPDATES")
            || reply->error() != QNetworkReply::NoError 
            || str.isEmpty()
        ) {
            _updateLabel->setText("");
            _updateBar->setVisible(false);
            return;
        }

        str.replace('+', ' ');
        str.remove("Update,");

        _updateLabel->setText(str);
        _updateBar->setVisible(true);
        adjustUpdatesBarHeight();
    }

    void MainWindow::on_closeButton_clicked()
    {
        _updateBar->setVisible(false);
    }

    void MainWindow::checkUpdates()
    {
        auto const& settings { AppRegistry::instance().settingsManager() };
        if (!settings->checkForUpdates() || settings->disableHttpsFeatures())
            return;

#ifdef _WIN32
        QString const OS = "win";
#elif __APPLE__
        QString const OS = "osx";
#elif __linux__
        QString const OS = "linux";
#else
        QString const OS = "unknown";
#endif

        // Build dbVersionsConnected in following format: "3.4.3,2.6.0,..."
        QString dbVersionsConnected;
        for (auto const& version : settings->dbVersionsConnected())
            dbVersionsConnected.append(version + ',');
        
        if (dbVersionsConnected.endsWith(','))
            dbVersionsConnected.chop(1);

        // softwareId=8: Robomongo product ID 
        QUrl url("https://updates.3t.io/check.php?os=" + OS + "&softwareId=8&softwareVersion=" +
                  QString(PROJECT_VERSION) + "&licenseInfo=FREE&setup=" + settings->anonymousID() + 
                  "&dbVersionsConnected=" + dbVersionsConnected + "&notify=true#");

        _networkAccessManager->get(QNetworkRequest(url));
    }
}
