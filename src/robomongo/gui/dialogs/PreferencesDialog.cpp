#include "robomongo/gui/dialogs/PreferencesDialog.h"

#include <QDialogButtonBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QMessageBox>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>

#include "robomongo/gui/GuiRegistry.h"
#include "robomongo/gui/AppStyle.h"
#include "robomongo/gui/utils/ComboBoxUtils.h"
#include "robomongo/core/utils/QtUtils.h"
#include "robomongo/core/AppRegistry.h"
#include "robomongo/core/settings/SettingsManager.h"
#include "robomongo/core/ai/OpenRouterClient.h"
#include "robomongo/core/settings/SettingsPaths.h"
#include "robomongo/core/vault/Vault.h"
#include "robomongo/core/vault/VaultSession.h"
#include "robomongo/gui/MainWindow.h"
#include "robomongo/gui/dialogs/MasterPasswordDialog.h"

namespace Robomongo
{
    PreferencesDialog::PreferencesDialog(QWidget *parent)
        : BaseClass(parent)
    {
        setWindowIcon(GuiRegistry::instance().mainWindowIcon());

        setWindowTitle("Preferences " PROJECT_NAME_TITLE);
        setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
        setFixedSize(height, width);

        QVBoxLayout *layout = new QVBoxLayout(this);

        QHBoxLayout *defLayout = new QHBoxLayout(this);
        QLabel *defDisplayModeLabel = new QLabel("Default display mode:");
        defLayout->addWidget(defDisplayModeLabel);
        _defDisplayModeComboBox = new QComboBox();
        QStringList modes;
        for (int i = Text; i <= Custom; ++i)
        {
            modes.append(convertViewModeToString(static_cast<ViewMode>(i)));
        }
        _defDisplayModeComboBox->addItems(modes);
        defLayout->addWidget(_defDisplayModeComboBox);
        layout->addLayout(defLayout);

        QHBoxLayout *timeZoneLayout = new QHBoxLayout(this);
        QLabel *timeZoneLabel = new QLabel("Display Dates in:");
        timeZoneLayout->addWidget(timeZoneLabel);
        _timeZoneComboBox = new QComboBox();
        QStringList times;
        for (int i = Utc; i <= LocalTime; ++i)
        {
            times.append(convertTimesToString(static_cast<SupportedTimes>(i)));
        }
        _timeZoneComboBox->addItems(times);
        timeZoneLayout->addWidget(_timeZoneComboBox);
        layout->addLayout(timeZoneLayout);

        QHBoxLayout *uuidEncodingLayout = new QHBoxLayout(this);
        QLabel *uuidEncodingLabel = new QLabel("Legacy UUID Encoding:");
        uuidEncodingLayout->addWidget(uuidEncodingLabel);
        _uuidEncodingComboBox = new QComboBox();
        QStringList uuids;
        for (int i = DefaultEncoding; i <= PythonLegacy; ++i)
        {
            uuids.append(convertUUIDEncodingToString(static_cast<UUIDEncoding>(i)));
        }
        _uuidEncodingComboBox->addItems(uuids);
        uuidEncodingLayout->addWidget(_uuidEncodingComboBox);
        layout->addLayout(uuidEncodingLayout);        

        _loadMongoRcJsCheckBox = new QCheckBox("Load .mongorc.js");
        layout->addWidget(_loadMongoRcJsCheckBox);

        _disabelConnectionShortcutsCheckBox = new QCheckBox("Disable connection shortcuts");
        layout->addWidget(_disabelConnectionShortcutsCheckBox);

        QHBoxLayout *stylesLayout = new QHBoxLayout(this);
        QLabel *stylesLabel = new QLabel("Styles:");
        stylesLayout->addWidget(stylesLabel);
        _stylesComboBox = new QComboBox();
        _stylesComboBox->addItems(AppStyleUtils::getSupportedStyles());
        stylesLayout->addWidget(_stylesComboBox);
        layout->addLayout(stylesLayout);   

        // --- AI assistant (OpenRouter) ---
        _aiClient = new ai::OpenRouterClient(this);

        auto *aiGroup = new QGroupBox(tr("AI Assistant (OpenRouter)"), this);
        auto *aiForm = new QFormLayout(aiGroup);
        aiForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

        _aiEnabledCheckBox = new QCheckBox(tr("Enable AI assistant"), aiGroup);
        aiForm->addRow(_aiEnabledCheckBox);

        _aiApiKeyEdit = new QLineEdit(aiGroup);
        _aiApiKeyEdit->setEchoMode(QLineEdit::Password);
        _aiApiKeyEdit->setPlaceholderText(QStringLiteral("sk-or-v1-..."));
        _aiApiKeyEdit->setToolTip(tr("Stored encrypted in the local config file."));
        aiForm->addRow(tr("API key:"), _aiApiKeyEdit);

        auto *modelRow = new QWidget(aiGroup);
        auto *modelLayout = new QHBoxLayout(modelRow);
        modelLayout->setContentsMargins(0, 0, 0, 0);
        _aiModelComboBox = new QComboBox(modelRow);
        _aiModelComboBox->setEditable(true);
        _aiModelComboBox->setToolTip(tr("For example: openrouter/auto, openai/gpt-4o-mini, "
                                        "anthropic/claude-3.5-sonnet."));
        modelLayout->addWidget(_aiModelComboBox, 1);
        _aiLoadModelsButton = new QPushButton(tr("Load models"), modelRow);
        modelLayout->addWidget(_aiLoadModelsButton);
        aiForm->addRow(tr("Model:"), modelRow);

        _aiTemperatureSpinBox = new QDoubleSpinBox(aiGroup);
        _aiTemperatureSpinBox->setRange(0.0, 2.0);
        _aiTemperatureSpinBox->setSingleStep(0.1);
        _aiTemperatureSpinBox->setDecimals(1);
        aiForm->addRow(tr("Temperature:"), _aiTemperatureSpinBox);

        _aiSampleSizeSpinBox = new QSpinBox(aiGroup);
        _aiSampleSizeSpinBox->setRange(1, 200);
        _aiSampleSizeSpinBox->setToolTip(tr("Documents sampled with the embedded driver to "
                                            "infer the collection schema."));
        aiForm->addRow(tr("Documents to sample:"), _aiSampleSizeSpinBox);

        _aiMaxFieldsSpinBox = new QSpinBox(aiGroup);
        _aiMaxFieldsSpinBox->setRange(10, 500);
        _aiMaxFieldsSpinBox->setToolTip(tr("Maximum number of fields described in the prompt."));
        aiForm->addRow(tr("Max fields in prompt:"), _aiMaxFieldsSpinBox);

        _aiIncludeSamplesCheckBox = new QCheckBox(
            tr("Include truncated sample values in the prompt"), aiGroup);
        _aiIncludeSamplesCheckBox->setToolTip(
            tr("Off by default: only field names and BSON types are sent."));
        aiForm->addRow(_aiIncludeSamplesCheckBox);

        _aiStreamingCheckBox = new QCheckBox(tr("Stream answers as they are generated"), aiGroup);
        aiForm->addRow(_aiStreamingCheckBox);

        _aiReasoningCheckBox = new QCheckBox(
            tr("Show the model reasoning (when the model supports it)"), aiGroup);
        _aiReasoningCheckBox->setToolTip(tr(
            "Reasoning is shown collapsed under each answer. It increases token usage."));
        aiForm->addRow(_aiReasoningCheckBox);

        _aiStatusLabel = new QLabel(aiGroup);
        _aiStatusLabel->setWordWrap(true);
        aiForm->addRow(_aiStatusLabel);

        layout->addWidget(aiGroup);

        VERIFY(connect(_aiLoadModelsButton, SIGNAL(clicked()), this, SLOT(ui_loadModels())));
        VERIFY(connect(_aiClient, &ai::OpenRouterClient::modelsReady, this,
            [this](const QStringList &modelIds) {
                _pendingModelIds = modelIds;

                QString const current = _aiModelComboBox->currentText();
                _aiModelComboBox->blockSignals(true);
                _aiModelComboBox->clear();
                _aiModelComboBox->addItems(modelIds);
                if (!current.isEmpty())
                    _aiModelComboBox->setCurrentText(current);
                _aiModelComboBox->blockSignals(false);

                _aiStatusLabel->setText(tr("%1 models available.").arg(modelIds.size()));
            }));
        VERIFY(connect(_aiClient, &ai::OpenRouterClient::failed, this,
            [this](const QString &message) {
                _aiStatusLabel->setText(QString("<span style='color:firebrick;'>%1</span>")
                    .arg(message.toHtmlEscaped()));
            }));

        // --- Master password / data encryption ---
        auto *securityGroup = new QGroupBox(tr("Data encryption"), this);
        auto *securityLayout = new QVBoxLayout(securityGroup);

        _masterPasswordStatusLabel = new QLabel(securityGroup);
        _masterPasswordStatusLabel->setWordWrap(true);
        securityLayout->addWidget(_masterPasswordStatusLabel);

        auto *securityButtons = new QHBoxLayout();
        _enableMasterPasswordButton = new QPushButton(tr("Set master password..."), securityGroup);
        _changeMasterPasswordButton = new QPushButton(tr("Change password..."), securityGroup);
        _disableMasterPasswordButton = new QPushButton(tr("Remove password..."), securityGroup);
        securityButtons->addWidget(_enableMasterPasswordButton);
        securityButtons->addWidget(_changeMasterPasswordButton);
        securityButtons->addWidget(_disableMasterPasswordButton);
        securityButtons->addStretch();
        securityLayout->addLayout(securityButtons);

        auto *autoLockRow = new QHBoxLayout();
        autoLockRow->addWidget(new QLabel(tr("Auto-lock after inactivity:"), securityGroup));
        _autoLockComboBox = new QComboBox(securityGroup);
        _autoLockComboBox->addItem(tr("Never"), 0);
        _autoLockComboBox->addItem(tr("5 minutes"), 5);
        _autoLockComboBox->addItem(tr("15 minutes"), 15);
        _autoLockComboBox->addItem(tr("30 minutes"), 30);
        _autoLockComboBox->addItem(tr("1 hour"), 60);
        autoLockRow->addWidget(_autoLockComboBox);
        autoLockRow->addStretch();
        securityLayout->addLayout(autoLockRow);

        layout->addWidget(securityGroup);

        VERIFY(connect(_enableMasterPasswordButton, SIGNAL(clicked()), this, SLOT(ui_enableMasterPassword())));
        VERIFY(connect(_changeMasterPasswordButton, SIGNAL(clicked()), this, SLOT(ui_changeMasterPassword())));
        VERIFY(connect(_disableMasterPasswordButton, SIGNAL(clicked()), this, SLOT(ui_disableMasterPassword())));

        QDialogButtonBox *buttonBox = new QDialogButtonBox(this);
        buttonBox->setOrientation(Qt::Horizontal);
        buttonBox->setStandardButtons(QDialogButtonBox::Cancel | QDialogButtonBox::Save);
        VERIFY(connect(buttonBox, SIGNAL(accepted()), this, SLOT(accept())));
        VERIFY(connect(buttonBox, SIGNAL(rejected()), this, SLOT(reject())));
        layout->addWidget(buttonBox);
        setLayout(layout);

        syncWithSettings();
    }

    void PreferencesDialog::syncWithSettings()
    {

        utils::setCurrentText(_defDisplayModeComboBox, convertViewModeToString(Robomongo::AppRegistry::instance().settingsManager()->viewMode()));
        utils::setCurrentText(_timeZoneComboBox, convertTimesToString(Robomongo::AppRegistry::instance().settingsManager()->timeZone()));
        utils::setCurrentText(_uuidEncodingComboBox, convertUUIDEncodingToString(Robomongo::AppRegistry::instance().settingsManager()->uuidEncoding()));
        _loadMongoRcJsCheckBox->setChecked(AppRegistry::instance().settingsManager()->loadMongoRcJs());
        _disabelConnectionShortcutsCheckBox->setChecked(AppRegistry::instance().settingsManager()->disableConnectionShortcuts());
        utils::setCurrentText(_stylesComboBox, Robomongo::AppRegistry::instance().settingsManager()->currentStyle());

        SettingsManager *settings = AppRegistry::instance().settingsManager();
        _aiEnabledCheckBox->setChecked(settings->aiEnabled());
        _aiApiKeyEdit->setText(settings->aiApiKey());
        _aiModelComboBox->clear();
        _aiModelComboBox->addItem(settings->aiModel().isEmpty()
            ? ai::OpenRouterClient::DefaultModel : settings->aiModel());
        _aiTemperatureSpinBox->setValue(settings->aiTemperature());
        _aiSampleSizeSpinBox->setValue(settings->aiSampleSize());
        _aiMaxFieldsSpinBox->setValue(settings->aiMaxContextFields());
        _aiIncludeSamplesCheckBox->setChecked(settings->aiIncludeSampleValues());
        _aiStreamingCheckBox->setChecked(settings->aiStreaming());
        _aiReasoningCheckBox->setChecked(settings->aiReasoning());
        _aiStatusLabel->clear();

        syncSecuritySection();
    }

    void PreferencesDialog::accept()
    {
        ViewMode mode = convertStringToViewMode(QtUtils::toStdString(_defDisplayModeComboBox->currentText()).c_str());
        Robomongo::AppRegistry::instance().settingsManager()->setViewMode(mode);

        SupportedTimes time = convertStringToTimes(QtUtils::toStdString(_timeZoneComboBox->currentText()).c_str());
        Robomongo::AppRegistry::instance().settingsManager()->setTimeZone(time);

        UUIDEncoding uuidC = convertStringToUUIDEncoding(QtUtils::toStdString(_uuidEncodingComboBox->currentText()).c_str());
        Robomongo::AppRegistry::instance().settingsManager()->setUuidEncoding(uuidC);

        AppRegistry::instance().settingsManager()->setLoadMongoRcJs(_loadMongoRcJsCheckBox->isChecked());
        AppRegistry::instance().settingsManager()->setDisableConnectionShortcuts(_disabelConnectionShortcutsCheckBox->isChecked());
        Robomongo::AppRegistry::instance().settingsManager()->setCurrentStyle(_stylesComboBox->currentText());

        SettingsManager *settings = AppRegistry::instance().settingsManager();
        settings->setAiEnabled(_aiEnabledCheckBox->isChecked());
        settings->setAiApiKey(_aiApiKeyEdit->text());
        settings->setAiModel(_aiModelComboBox->currentText());
        settings->setAiTemperature(_aiTemperatureSpinBox->value());
        settings->setAiSampleSize(_aiSampleSizeSpinBox->value());
        settings->setAiMaxContextFields(_aiMaxFieldsSpinBox->value());
        settings->setAiIncludeSampleValues(_aiIncludeSamplesCheckBox->isChecked());
        settings->setAiStreaming(_aiStreamingCheckBox->isChecked());
        settings->setAutoLockMinutes(_autoLockComboBox->currentData().toInt());
        settings->setAiReasoning(_aiReasoningCheckBox->isChecked());
        AppStyleUtils::applyStyle(_stylesComboBox->currentText());
        Robomongo::AppRegistry::instance().settingsManager()->save();

        return BaseClass::accept();
    }

    void PreferencesDialog::syncSecuritySection()
    {
        SettingsManager *settings = AppRegistry::instance().settingsManager();
        bool const enabled = settings->masterPasswordEnabled();

        _masterPasswordStatusLabel->setText(enabled
            ? tr("<b>Enabled.</b> The catalog, credentials and saved AI conversations are "
                 "encrypted with your master password (<code>%1</code>).")
                  .arg(SettingsPaths::vaultFile().toHtmlEscaped())
            : tr("<b>Not enabled.</b> Data is stored unencrypted in <code>%1</code>. "
                 "Set a master password to encrypt it.")
                  .arg(SettingsPaths::jsonFile().toHtmlEscaped()));

        _enableMasterPasswordButton->setVisible(!enabled);
        _changeMasterPasswordButton->setVisible(enabled);
        _disableMasterPasswordButton->setVisible(enabled);

        int const minutes = settings->autoLockMinutes();
        int const index = _autoLockComboBox->findData(minutes);
        _autoLockComboBox->setCurrentIndex(index >= 0 ? index : 0);
        _autoLockComboBox->setEnabled(enabled);
    }

    void PreferencesDialog::ui_enableMasterPassword()
    {
        SettingsManager *settings = AppRegistry::instance().settingsManager();

        QByteArray key;
        QByteArray salt;
        int autoLock = _autoLockComboBox->currentData().toInt();

        if (!MasterPasswordDialog::promptCreate(this, QString(), QString(), &key, &salt, &autoLock))
            return;

        settings->setAutoLockMinutes(autoLock);
        QString error;
        if (!settings->enableMasterPassword(key, salt, &error)) {
            QMessageBox::warning(this, tr("Data encryption"),
                tr("Could not encrypt the data: %1").arg(error));
        }

        Robomongo::vault::Vault::cleanse(key);
        syncSecuritySection();

        if (auto *window = qobject_cast<Robomongo::MainWindow *>(parentWidget()))
            window->startAutoLockTimer();
    }

    void PreferencesDialog::ui_changeMasterPassword()
    {
        if (!MasterPasswordDialog::verifyMasterPassword(this))
            return;

        SettingsManager *settings = AppRegistry::instance().settingsManager();

        QByteArray key;
        QByteArray salt;
        int autoLock = _autoLockComboBox->currentData().toInt();

        if (!MasterPasswordDialog::promptCreate(this, QString(), QString(), &key, &salt, &autoLock))
            return;

        settings->setAutoLockMinutes(autoLock);
        QString error;
        if (!settings->changeMasterPassword(key, &error)) {
            QMessageBox::warning(this, tr("Data encryption"),
                tr("Could not re-encrypt the data: %1").arg(error));
        }

        Robomongo::vault::Vault::cleanse(key);
        syncSecuritySection();
    }

    void PreferencesDialog::ui_disableMasterPassword()
    {
        if (!MasterPasswordDialog::verifyMasterPassword(this))
            return;

        if (QMessageBox::question(this, tr("Data encryption"),
                tr("Remove the master password? The stored connections, credentials and "
                   "saved conversations will be written unencrypted on disk."),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }

        SettingsManager *settings = AppRegistry::instance().settingsManager();
        QString error;
        if (!settings->disableMasterPassword(&error)) {
            QMessageBox::warning(this, tr("Data encryption"),
                tr("Could not remove the master password: %1").arg(error));
        }

        syncSecuritySection();
    }

    void PreferencesDialog::ui_loadModels()
    {
        QString const key = _aiApiKeyEdit->text().trimmed();
        if (key.isEmpty()) {
            _aiStatusLabel->setText(
                tr("<span style='color:firebrick;'>Enter an API key first.</span>"));
            return;
        }

        _aiStatusLabel->setText(tr("Loading model list..."));
        _aiClient->setApiKey(key);
        _aiClient->listModels();
    }
}
