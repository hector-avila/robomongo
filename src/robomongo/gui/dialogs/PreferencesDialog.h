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
        enum { height = 800, width = 560};
    public Q_SLOTS:
        virtual void accept();
        void ui_loadModels();
    private:
        void syncWithSettings();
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
    };
}
