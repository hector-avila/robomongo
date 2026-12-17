#pragma once

#include <QMainWindow>
#include <QSystemTrayIcon>

QT_BEGIN_NAMESPACE
class QActionGroup;
class QLabel;
class QMenu;
class QToolBar;
class QDockWidget;
class QToolButton;
class QPushButton;
class QTreeWidgetItem;
class QNetworkReply;
class QNetworkAccessManager;
QT_END_NAMESPACE

namespace Robomongo
{
    class ConnectionFailedEvent;
    class ScriptExecutingEvent;
    class ScriptExecutedEvent;
    class OperationFailedEvent;

    class QueryWidgetUpdatedEvent;
    class WorkAreaTabWidget;
    class ConnectionMenu;
    class App;
    class ExplorerWidget;
    class AiAssistantWidget;
    class LockOverlay;

    class MainWindow : public QMainWindow
    {
        Q_OBJECT

    public:
        typedef QMainWindow BaseClass;
        MainWindow();


        /**
         * @brief Database explorer, if it was created.
         */
        ExplorerWidget* explorerWidget() const { return _explorer; }

        /**
         * @brief AI assistant dock content, if it was created.
         */
        AiAssistantWidget* aiAssistantWidget() const { return _aiAssistant; }

        /**
         * @brief Work area (query/script tabs).
         */
        WorkAreaTabWidget* workAreaWidget() const { return _workArea; }
        void showQueryWidgetProgressBar() const;
        void hideQueryWidgetProgressBar() const;

    public Q_SLOTS:
        void manageConnections();
        void lockNow();
        void startAutoLockTimer();

        /** Opens the connections dialog at the end of the startup sequence. */

        /** Opens the connections dialog at the end of the startup sequence. */
        void openStartupConnections();
        void toggleOrientation();
        void enterTextMode();
        void enterTreeMode();
        void enterTableMode();
        void enterCustomMode();
        void toggleAutoExpand();
        void toggleAutoExec();
        void toggleLineNumbers();
        void executeScript();
        void stopScript();
        void toggleFullScreen2();
        void selectNextTab();
        void selectPrevTab();
        void duplicateTab();
        void refreshConnections();
        void refreshDatabaseSizes();
        void aboutRobomongo();
        void open();
        void save();
        void saveAs();
        void changeStyle(QAction *);
        void exit();

        void setDefaultUuidEncoding();
        void setJavaUuidEncoding();
        void setCSharpUuidEncoding();
        void setPythonUuidEncoding();
        void setShellAutocompletionAll();
        void setShellAutocompletionNoCollectionNames();
        void setShellAutocompletionNone();
        void setDisableConnectionShortcuts();

        void toggleLogs(bool show);
        void connectToServer(QAction *action);
        void handle(ConnectionFailedEvent *event);
        void handle(ScriptExecutingEvent *event);
        void handle(ScriptExecutedEvent *event);
        void handle(QueryWidgetUpdatedEvent *event);
        void handle(OperationFailedEvent *event);

    protected:
        bool eventFilter(QObject *target, QEvent *event) override;
        void keyPressEvent(QKeyEvent *event) override;
        void closeEvent(QCloseEvent *event) override;
        void hideEvent(QHideEvent *event) override;
        void showEvent(QShowEvent *event) override;
        void resizeEvent(QResizeEvent* event) override;
        
    private Q_SLOTS:
        void updateMenus();
        void setUtcTimeZone();

        /** Rebuilds "Display Dates In..." from the enabled zones. */
        void rebuildTimeZoneMenu();

        /** Selects UTC (empty id) or an IANA zone and persists it. */
        void applyTimeZone(const QString &zoneId);
        void setLocalTimeZone();
        void openPreferences();

        void onConnectToolbarVisibilityChanged(bool isVisisble);
        void onOpenSaveToolbarVisibilityChanged(bool isVisisble);
        void onExecToolbarVisibilityChanged(bool isVisisble);
        void onExplorerVisibilityChanged(bool isVisisble);
        void on_tabChange();

        void toggleMinimize();
        void trayActivated(QSystemTrayIcon::ActivationReason reason);
        void toggleMinimizeToTray();

        // On application focus changes
        void on_focusChanged();

        void on_networkReply(QNetworkReply* reply);
        void on_closeButton_clicked();
        
        void checkUpdates();
        void toggleCheckUpdates();
        void openShellTimeoutDialog();

    private:
        void updateConnectionsMenu();
        void createDatabaseExplorer();
        void createTabs();
        void createStylesMenu();
        void createStatusBar();
        void restoreWindowSettings();
        void saveWindowSettings() const;
        void adjustUpdatesBarHeight();

        QDockWidget *_logDock;
        QDockWidget *_aiDock = nullptr;
        QActionGroup *_timeMenuGroup = nullptr;
        QMenu *_timeMenu = nullptr;
        LockOverlay *_lockOverlay;
        QTimer *_autoLockTimer;
        bool _autoLockActive;
        AiAssistantWidget *_aiAssistant = nullptr;

        WorkAreaTabWidget *_workArea;

        ExplorerWidget* _explorer;

        App *_app;

        ConnectionMenu *_connectionsMenu;
        QToolButton *_connectButton;
        QMenu *_viewMenu;
        QMenu *_toolbarsMenu;
        QAction *_connectAction;
        // Open/Save tool bar
        QAction *_openAction;
        QAction *_saveAction;
        QAction *_saveAsAction;
        QAction *_refreshDatabaseSizesAction;
        // Execution tool bar
        QAction *_executeAction;
        QAction *_stopAction;
        QAction *_orientationAction;
        QToolBar *_execToolBar;
        QToolBar *_updateBar;
        QLabel *_updateLabel;
        QPushButton* _closeButton;

        QNetworkAccessManager *_networkAccessManager;
        QAction *_lockNowAction = nullptr;

#if defined(Q_OS_WIN)
        QSystemTrayIcon *_trayIcon;
#endif

        bool _allowExit;

        // Maximize once the startup connections dialog has been dismissed.
        bool _startupMaximizeApplied = false;
        bool _updateMenusAtStart = true;
    };

}
