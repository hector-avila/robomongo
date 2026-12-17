#pragma  once

#include <QDialog>
#include <QStringList>

QT_BEGIN_NAMESPACE
class QComboBox;
class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QPushButton;
QT_END_NAMESPACE

namespace Robomongo
{
    namespace ai
    {
        class OpenRouterClient;
    }

    class PreferencesDialog : public QDialog
    {
        Q_OBJECT

    public:
        typedef QDialog BaseClass;
        explicit PreferencesDialog(QWidget *parent);
        enum { height = 900, width = 600};
    public Q_SLOTS:
        virtual void accept();
        void ui_loadModels();

        /** Master password: create, change or remove the vault. */
        void ui_enableMasterPassword();
        void ui_changeMasterPassword();
        void ui_disableMasterPassword();
    private:
        void syncWithSettings();
        void syncSecuritySection();
    private:
        QComboBox *_defDisplayModeComboBox;
        QComboBox *_timeZoneComboBox;
        QComboBox *_uuidEncodingComboBox;
        QCheckBox *_loadMongoRcJsCheckBox;
        QCheckBox *_disabelConnectionShortcutsCheckBox;
        QComboBox *_stylesComboBox;

        // AI assistant (OpenRouter)
        QCheckBox *_aiEnabledCheckBox;
        QLineEdit *_aiApiKeyEdit;
        QComboBox *_aiModelComboBox;
        QPushButton *_aiLoadModelsButton;
        QDoubleSpinBox *_aiTemperatureSpinBox;
        QCheckBox *_aiIncludeSamplesCheckBox;
        QCheckBox *_aiStreamingCheckBox;
        QCheckBox *_aiReasoningCheckBox;
        QSpinBox *_aiSampleSizeSpinBox;
        QSpinBox *_aiMaxFieldsSpinBox;
        QLabel *_aiStatusLabel;
        QStringList _pendingModelIds;
        ai::OpenRouterClient *_aiClient;

        // Master password
        QLabel *_masterPasswordStatusLabel;
        QPushButton *_enableMasterPasswordButton;
        QPushButton *_changeMasterPasswordButton;
        QPushButton *_disableMasterPasswordButton;
        QComboBox *_autoLockComboBox;
    };
}
