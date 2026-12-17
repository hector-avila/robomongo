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
#include <QScrollArea>
#include <QTabWidget>
#include <QListWidget>
#include <QTimeZone>
#include <QFontDatabase>
#include <QPlainTextEdit>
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
#include "robomongo/core/shell/ShellRc.h"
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
        setMinimumSize(580, 500);
        resize(width, height);

        // Three tabs keep the dialog usable on small screens (the content used
        // to need more than 1000 px in a single column).
        auto *tabs = new QTabWidget(this);
        auto *generalTab = new QWidget(tabs);
        auto *aiTab = new QWidget(tabs);
        auto *securityTab = new QWidget(tabs);
        auto *scriptTab = new QWidget(tabs);
        auto *generalLayout = new QVBoxLayout(generalTab);
        auto *aiLayout = new QVBoxLayout(aiTab);
        auto *securityTabLayout = new QVBoxLayout(securityTab);
        auto *scriptTabLayout = new QVBoxLayout(scriptTab);

        QVBoxLayout *layout = new QVBoxLayout(this);
        layout->addWidget(tabs);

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
        generalLayout->addLayout(defLayout);

        // --- Time zones available in "Display Dates In..." ---
        auto *timeZoneGroup = new QGroupBox(tr("Date display"), this);
        auto *timeZoneLayout = new QVBoxLayout(timeZoneGroup);

        auto *timeZoneHint = new QLabel(tr(
            "UTC is always available. Enable the time zones you want to appear in "
            "Options \u2192 Display Dates In..."), timeZoneGroup);
        timeZoneHint->setWordWrap(true);
        timeZoneLayout->addWidget(timeZoneHint);

        _timeZoneFilterEdit = new QLineEdit(timeZoneGroup);
        _timeZoneFilterEdit->setPlaceholderText(tr("Filter (e.g. America/Mexico, Europe/Madrid)"));
        _timeZoneFilterEdit->setClearButtonEnabled(true);
        timeZoneLayout->addWidget(_timeZoneFilterEdit);

        _timeZoneList = new QListWidget(timeZoneGroup);
        _timeZoneList->setMaximumHeight(170);
        _timeZoneList->setSelectionMode(QAbstractItemView::NoSelection);

        QList<QByteArray> const zoneIds = QTimeZone::availableTimeZoneIds();
        for (auto const &id : zoneIds) {
            auto *item = new QListWidgetItem(QString::fromUtf8(id), _timeZoneList);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Unchecked);
        }
        timeZoneLayout->addWidget(_timeZoneList);

        VERIFY(connect(_timeZoneFilterEdit, &QLineEdit::textChanged, this,
            [this](const QString &text) {
                for (int i = 0; i < _timeZoneList->count(); ++i) {
                    QListWidgetItem *item = _timeZoneList->item(i);
                    item->setHidden(!text.isEmpty()
                        && !item->text().contains(text, Qt::CaseInsensitive));
                }
            }));

        generalLayout->addWidget(timeZoneGroup);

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
        generalLayout->addLayout(uuidEncodingLayout);

        _disabelConnectionShortcutsCheckBox = new QCheckBox("Disable connection shortcuts");
        generalLayout->addWidget(_disabelConnectionShortcutsCheckBox);

        QHBoxLayout *stylesLayout = new QHBoxLayout(this);
        QLabel *stylesLabel = new QLabel("Styles:");
        stylesLayout->addWidget(stylesLabel);
        _stylesComboBox = new QComboBox();
        _stylesComboBox->addItems(AppStyleUtils::getSupportedStyles());
        stylesLayout->addWidget(_stylesComboBox);
        generalLayout->addLayout(stylesLayout);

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

        aiLayout->addWidget(aiGroup);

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

        securityTabLayout->addWidget(securityGroup);

        VERIFY(connect(_enableMasterPasswordButton, SIGNAL(clicked()), this, SLOT(ui_enableMasterPassword())));
        VERIFY(connect(_changeMasterPasswordButton, SIGNAL(clicked()), this, SLOT(ui_changeMasterPassword())));
        VERIFY(connect(_disableMasterPasswordButton, SIGNAL(clicked()), this, SLOT(ui_disableMasterPassword())));

        generalLayout->addStretch();
        aiLayout->addStretch();
        securityTabLayout->addStretch();

        // --- Shell startup script (rc.js) ---
        auto *scriptHint = new QLabel(tr(
            "This script runs in every new shell, so the functions you define here are "
            "available in all query tabs. It is stored in <code>%1</code> and encrypted "
            "when a master password is configured.").arg(ShellRc::plainPath().toHtmlEscaped()),
            scriptTab);
        scriptHint->setWordWrap(true);
        scriptTabLayout->addWidget(scriptHint);

        _shellScriptStatusLabel = new QLabel(scriptTab);
        _shellScriptStatusLabel->setWordWrap(true);
        scriptTabLayout->addWidget(_shellScriptStatusLabel);

        _shellScriptEdit = new QPlainTextEdit(scriptTab);
        _shellScriptEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        _shellScriptEdit->setPlaceholderText(tr(
            "// Example: a helper available in every query tab\n"
            "DB.countActive = function (coll) {\n"
            "    return db.getCollection(coll).count({ active: true });\n"
            "};"));
        scriptTabLayout->addWidget(_shellScriptEdit, 1);

        auto *scriptButtons = new QHBoxLayout();
        _importLegacyScriptButton = new QPushButton(tr("Import from legacy scripts..."), scriptTab);
        _importLegacyScriptButton->setToolTip(tr(
            "Appends ~/.mongorc.js and ~/.robomongorc.js to this file, so you can review "
            "the result before saving. Requires a master password."));

        auto *reloadScript = new QPushButton(tr("Reload"), scriptTab);
        auto *saveScript = new QPushButton(tr("Save"), scriptTab);
        auto *clearScript = new QPushButton(tr("Remove"), scriptTab);
        scriptButtons->addWidget(_importLegacyScriptButton);
        scriptButtons->addWidget(reloadScript);
        scriptButtons->addWidget(saveScript);
        scriptButtons->addWidget(clearScript);
        scriptButtons->addStretch();
        scriptTabLayout->addLayout(scriptButtons);

        VERIFY(connect(_importLegacyScriptButton, SIGNAL(clicked()), this, SLOT(ui_importLegacyScripts())));
        VERIFY(connect(reloadScript, SIGNAL(clicked()), this, SLOT(ui_reloadShellScript())));
        VERIFY(connect(saveScript, SIGNAL(clicked()), this, SLOT(ui_saveShellScript())));
        VERIFY(connect(clearScript, &QPushButton::clicked, this, [this]() {
            _shellScriptEdit->clear();
            ui_saveShellScript();
        }));

        tabs->addTab(generalTab, tr("General"));
        tabs->addTab(aiTab, tr("AI Assistant"));
        tabs->addTab(securityTab, tr("Security"));
        tabs->addTab(scriptTab, tr("Shell script"));

        QDialogButtonBox *buttonBox = new QDialogButtonBox(this);
        buttonBox->setOrientation(Qt::Horizontal);
        buttonBox->setStandardButtons(QDialogButtonBox::Cancel | QDialogButtonBox::Save);
        VERIFY(connect(buttonBox, SIGNAL(accepted()), this, SLOT(accept())));
        VERIFY(connect(buttonBox, SIGNAL(rejected()), this, SLOT(reject())));
        layout->addWidget(buttonBox);

        syncWithSettings();
    }

    void PreferencesDialog::syncWithSettings()
    {

        utils::setCurrentText(_defDisplayModeComboBox, convertViewModeToString(Robomongo::AppRegistry::instance().settingsManager()->viewMode()));
        // Enabled time zones (the list is huge: mark the ones in use).
        SettingsManager const *timeZoneSettings = AppRegistry::instance().settingsManager();
        QStringList const enabledZones = timeZoneSettings->timeZoneOptions();
        for (int i = 0; i < _timeZoneList->count(); ++i) {
            QListWidgetItem *item = _timeZoneList->item(i);
            item->setCheckState(enabledZones.contains(item->text()) ? Qt::Checked : Qt::Unchecked);
        }
        utils::setCurrentText(_uuidEncodingComboBox, convertUUIDEncodingToString(Robomongo::AppRegistry::instance().settingsManager()->uuidEncoding()));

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
        ui_reloadShellScript();
    }

    void PreferencesDialog::accept()
    {
        ViewMode mode = convertStringToViewMode(QtUtils::toStdString(_defDisplayModeComboBox->currentText()).c_str());
        Robomongo::AppRegistry::instance().settingsManager()->setViewMode(mode);

        UUIDEncoding uuidC = convertStringToUUIDEncoding(QtUtils::toStdString(_uuidEncodingComboBox->currentText()).c_str());
        Robomongo::AppRegistry::instance().settingsManager()->setUuidEncoding(uuidC);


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

        // Time zones enabled for the menu: UTC stays implicit, so an empty list
        // is valid and means "only UTC".
        QStringList enabledZones;
        for (int i = 0; i < _timeZoneList->count(); ++i) {
            QListWidgetItem *item = _timeZoneList->item(i);
            if (item->checkState() == Qt::Checked)
                enabledZones << item->text();
        }
        settings->setTimeZoneOptions(enabledZones);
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

    void PreferencesDialog::ui_reloadShellScript()
    {
        QString error;
        QByteArray const content = ShellRc::read(&error);
        _shellScriptEdit->setPlainText(QString::fromUtf8(content));
        updateShellScriptStatus(error);
    }

    void PreferencesDialog::ui_importLegacyScripts()
    {
        auto const legacy = ShellRc::legacyFiles();
        if (legacy.isEmpty())
            return;

        if (!AppRegistry::instance().settingsManager()->masterPasswordEnabled()) {
            QMessageBox::information(this, tr("Import shell scripts"),
                tr("Set a master password first: imported scripts are stored encrypted."));
            return;
        }

        QStringList paths;
        for (auto const &file : legacy)
            if (!file.empty)
                paths << file.path;

        if (paths.isEmpty()) {
            QMessageBox::information(this, tr("Import shell scripts"),
                tr("The scripts found are empty."));
            return;
        }

        // No se escribe nada: se vuelca al editor para revisar y guardar.
        QByteArray const combined = ShellRc::combineForImport(paths,
            _shellScriptEdit->toPlainText().toUtf8());

        _shellScriptEdit->setPlainText(QString::fromUtf8(combined));
        _shellScriptStatusLabel->setText(tr(
            "<b>Review the imported content and press Save.</b> Nothing has been written yet."));
    }

    void PreferencesDialog::ui_saveShellScript()
    {
        QString error;
        bool const ok = ShellRc::write(_shellScriptEdit->toPlainText().toUtf8(), &error);
        updateShellScriptStatus(ok ? QString() : error);
    }

    void PreferencesDialog::updateShellScriptStatus(const QString &error)
    {
        if (!error.isEmpty()) {
            _shellScriptStatusLabel->setText(QString("<span style='color:firebrick;'>%1</span>")
                .arg(error.toHtmlEscaped()));
            return;
        }

        QString const storage = ShellRc::isEncrypted()
            ? tr("encrypted with your master password")
            : tr("plain text (set a master password to encrypt it)");

        QString text = tr("Stored in <code>%1</code> &mdash; %2")
            .arg((ShellRc::isEncrypted() ? ShellRc::encryptedPath() : ShellRc::plainPath())
                     .toHtmlEscaped(),
                 storage);

        auto const legacy = ShellRc::legacyFiles();
        if (!legacy.isEmpty()) {
            QStringList names;
            for (auto const &file : legacy)
                names << file.name;

            bool const hasMasterPassword =
                AppRegistry::instance().settingsManager()->masterPasswordEnabled();

            text += hasMasterPassword
                ? tr("<br/>Legacy scripts available to import: %1")
                      .arg(names.join(QStringLiteral(", ")))
                : tr("<br/><b>You have shell scripts from a previous version</b> (%1). "
                     "Set a master password to import them.")
                      .arg(names.join(QStringLiteral(", ")));
        }

        _shellScriptStatusLabel->setText(text);

        _importLegacyScriptButton->setEnabled(!legacy.isEmpty()
            && AppRegistry::instance().settingsManager()->masterPasswordEnabled());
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
