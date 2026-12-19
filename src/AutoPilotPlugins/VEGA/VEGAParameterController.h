#pragma once

#include <QtCore/QAbstractListModel>
#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariantList>
#include <QtQmlIntegration/QtQmlIntegration>

#include "MAVLinkMessageType.h"

class Fact;
class Vehicle;

/// Single VEGA ARIES parameter row combining authoritative metadata, confirmed vehicle value,
/// local unapplied draft text, and explicit MAVLink write status.
class VEGAParameterEntry : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")

    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString group READ group CONSTANT)
    Q_PROPERTY(int index READ index CONSTANT)
    Q_PROPERTY(QString typeLabel READ typeLabel CONSTANT)
    Q_PROPERTY(QString units READ units CONSTANT)
    Q_PROPERTY(QString shortDescription READ shortDescription CONSTANT)
    Q_PROPERTY(QString longDescription READ longDescription CONSTANT)
    Q_PROPERTY(int minValue READ minValue CONSTANT)
    Q_PROPERTY(int maxValue READ maxValue CONSTANT)
    Q_PROPERTY(int defaultValue READ defaultValue CONSTANT)
    Q_PROPERTY(bool readOnly READ readOnly CONSTANT)
    Q_PROPERTY(bool rebootRequired READ rebootRequired CONSTANT)
    Q_PROPERTY(bool volatileStorage READ volatileStorage NOTIFY entryChanged)
    Q_PROPERTY(bool hasEnumValues READ hasEnumValues CONSTANT)
    Q_PROPERTY(QVariantList enumOptions READ enumOptions CONSTANT)

    Q_PROPERTY(bool presentOnVehicle READ presentOnVehicle NOTIFY entryChanged)
    Q_PROPERTY(int confirmedValue READ confirmedValue NOTIFY entryChanged)
    Q_PROPERTY(int flashValue READ flashValue NOTIFY entryChanged)
    Q_PROPERTY(bool flashDirty READ flashDirty NOTIFY entryChanged)
    Q_PROPERTY(bool rebootPending READ rebootPending NOTIFY entryChanged)
    Q_PROPERTY(QString storageStateLabel READ storageStateLabel NOTIFY entryChanged)
    Q_PROPERTY(QString confirmedDisplayValue READ confirmedDisplayValue NOTIFY entryChanged)
    Q_PROPERTY(QString draftText READ draftText NOTIFY entryChanged)
    Q_PROPERTY(bool draftValid READ draftValid NOTIFY entryChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY entryChanged)
    Q_PROPERTY(int writeState READ writeState NOTIFY entryChanged)
    Q_PROPERTY(QString writeStateLabel READ writeStateLabel NOTIFY entryChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY entryChanged)
    Q_PROPERTY(bool isModifiedFromDefault READ isModifiedFromDefault NOTIFY entryChanged)

public:
    explicit VEGAParameterEntry(QObject* parent = nullptr);

    QString name() const { return _name; }

    QString group() const { return _group; }

    int index() const { return _index; }

    QString typeLabel() const { return _typeLabel; }

    QString units() const { return _units; }

    QString shortDescription() const { return _shortDescription; }

    QString longDescription() const { return _longDescription; }

    int minValue() const { return _minValue; }

    int maxValue() const { return _maxValue; }

    int defaultValue() const { return _defaultValue; }

    bool readOnly() const { return _readOnly; }

    bool rebootRequired() const { return _rebootRequired; }

    bool volatileStorage() const { return _volatileStorage; }

    bool hasEnumValues() const { return !_enumOptions.isEmpty(); }

    QVariantList enumOptions() const { return _enumOptions; }

    bool presentOnVehicle() const { return _presentOnVehicle; }

    int confirmedValue() const { return _confirmedValue; }

    int flashValue() const { return _flashValue; }

    bool flashDirty() const
    {
        return _presentOnVehicle && !_readOnly && _flashBaselineInit && (_confirmedValue != _flashValue);
    }

    bool rebootPending() const
    {
        return _presentOnVehicle && _rebootRequired && _bootBaselineInit && (_confirmedValue != _bootedValue);
    }

    QString storageStateLabel() const;

    QString confirmedDisplayValue() const;

    QString draftText() const { return _draftText; }

    bool draftValid() const { return _draftValid; }

    bool dirty() const { return _dirty; }

    int writeState() const { return _writeState; }

    QString writeStateLabel() const;

    QString statusMessage() const { return _statusMessage; }

    bool isModifiedFromDefault() const { return _presentOnVehicle && (_confirmedValue != _defaultValue); }

    QString formatValueWithUnits(int value) const;

signals:
    void entryChanged();

private:
    friend class VEGAParameterController;
    friend class VEGAParameterListModel;

    QString _name;
    QString _group;
    int _index = -1;
    QString _typeLabel;
    QString _units;
    QString _shortDescription;
    QString _longDescription;
    qint32 _minValue = 0;
    qint32 _maxValue = 0;
    qint32 _defaultValue = 0;
    bool _readOnly = false;
    bool _rebootRequired = false;
    bool _volatileStorage = true;
    QVariantList _enumOptions;
    QHash<int, QString> _enumLabels;

    bool _presentOnVehicle = false;
    qint32 _confirmedValue = 0;
    qint32 _flashValue = 0;
    qint32 _bootedValue = 0;
    bool _flashBaselineInit = false;
    bool _bootBaselineInit = false;
    QString _draftText;
    bool _draftValid = true;
    bool _dirty = false;
    int _writeState = 0;
    QString _statusMessage;
};

/// Filterable list model backing the VEGA parameter browser.
class VEGAParameterListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")

    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles
    {
        EntryRole = Qt::UserRole + 1,
        NameRole,
        GroupRole,
        ReadOnlyRole,
        DirtyRole,
        WriteStateRole,
    };

    explicit VEGAParameterListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE VEGAParameterEntry* entryAt(int row) const;
    void setEntries(const QList<VEGAParameterEntry*>& entries);
    void setFilter(const QString& searchText, const QString& categoryFilter, const QString& typeFilter,
                   const QString& editableFilter, const QString& stateFilter);
    void rebuildFilter();

signals:
    void countChanged();

private:
    [[nodiscard]] bool _matchesFilter(const VEGAParameterEntry* entry) const;

    QList<VEGAParameterEntry*> _allEntries;
    QList<VEGAParameterEntry*> _filteredEntries;
    QString _searchText;
    QString _categoryFilter = QStringLiteral("All");
    QString _typeFilter = QStringLiteral("All");
    QString _editableFilter = QStringLiteral("All");
    QString _stateFilter = QStringLiteral("All");
};

/// Authoritative VEGA ARIES parameter lifecycle, validation, and confirmed-RAM sync controller.
/// Separates firmware-confirmed RAM values from local drafts and guards against concurrent writes.
class VEGAParameterController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
    Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")

    Q_PROPERTY(ReadState readState READ readState NOTIFY stateChanged)
    Q_PROPERTY(QString readStateLabel READ readStateLabel NOTIFY stateChanged)
    Q_PROPERTY(QString readStatusMessage READ readStatusMessage NOTIFY stateChanged)
    Q_PROPERTY(double readProgress READ readProgress NOTIFY stateChanged)
    Q_PROPERTY(int expectedCount READ expectedCount CONSTANT)
    Q_PROPERTY(int loadedCount READ loadedCount NOTIFY stateChanged)
    Q_PROPERTY(int missingCount READ missingCount NOTIFY stateChanged)
    Q_PROPERTY(QStringList missingParameterNames READ missingParameterNames NOTIFY stateChanged)

    Q_PROPERTY(bool writeInProgress READ writeInProgress NOTIFY stateChanged)
    Q_PROPERTY(QString activeWriteParameter READ activeWriteParameter NOTIFY stateChanged)
    Q_PROPERTY(int dirtyCount READ dirtyCount NOTIFY dirtyCountChanged)
    Q_PROPERTY(bool hasDirtyParameters READ hasDirtyParameters NOTIFY dirtyCountChanged)
    Q_PROPERTY(int flashDirtyCount READ flashDirtyCount NOTIFY flashStateChanged)
    Q_PROPERTY(bool hasFlashDirtyParameters READ hasFlashDirtyParameters NOTIFY flashStateChanged)
    Q_PROPERTY(int rebootRequiredCount READ rebootRequiredCount NOTIFY flashStateChanged)
    Q_PROPERTY(bool hasRebootRequired READ hasRebootRequired NOTIFY flashStateChanged)
    Q_PROPERTY(bool calVolatile READ calVolatile NOTIFY flashStateChanged)
    Q_PROPERTY(int storSeq READ storSeq NOTIFY flashStateChanged)
    Q_PROPERTY(bool storageFallbackActive READ storageFallbackActive NOTIFY flashStateChanged)
    Q_PROPERTY(bool storageOperationInProgress READ storageOperationInProgress NOTIFY flashStateChanged)
    Q_PROPERTY(bool canSaveToFlash READ canSaveToFlash NOTIFY flashStateChanged)
    Q_PROPERTY(QVariantList importPreviewItems READ importPreviewItems NOTIFY importPreviewChanged)
    Q_PROPERTY(int importChangedCount READ importChangedCount NOTIFY importPreviewChanged)
    Q_PROPERTY(int importValidCount READ importValidCount NOTIFY importPreviewChanged)
    Q_PROPERTY(int importInvalidCount READ importInvalidCount NOTIFY importPreviewChanged)
    Q_PROPERTY(QString importSummary READ importSummary NOTIFY importPreviewChanged)
    Q_PROPERTY(QString lastBannerMessage READ lastBannerMessage NOTIFY bannerChanged)
    Q_PROPERTY(int lastBannerSeverity READ lastBannerSeverity NOTIFY bannerChanged)

    Q_PROPERTY(VEGAParameterListModel* parameterModel READ parameterModel CONSTANT)
    Q_PROPERTY(VEGAParameterEntry* selectedEntry READ selectedEntry NOTIFY selectedEntryChanged)
    Q_PROPERTY(QString selectedName READ selectedName WRITE selectParameter NOTIFY selectedEntryChanged)

    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY filterChanged)
    Q_PROPERTY(QString categoryFilter READ categoryFilter WRITE setCategoryFilter NOTIFY filterChanged)
    Q_PROPERTY(QString typeFilter READ typeFilter WRITE setTypeFilter NOTIFY filterChanged)
    Q_PROPERTY(QString editableFilter READ editableFilter WRITE setEditableFilter NOTIFY filterChanged)
    Q_PROPERTY(QString stateFilter READ stateFilter WRITE setStateFilter NOTIFY filterChanged)
    Q_PROPERTY(QStringList availableCategories READ availableCategories CONSTANT)
    Q_PROPERTY(QStringList availableTypes READ availableTypes CONSTANT)

public:
    enum class ReadState
    {
        NotLoaded = 0,
        Loading,
        Loaded,
        PartialMissing,
        FailedTimeout,
        Disconnected,
    };
    Q_ENUM(ReadState)

    enum class WriteState
    {
        Loaded = 0,
        ModifiedLocally,
        WritePending,
        WriteConfirmed,
        WriteRejected,
        WriteTimedOut,
        ConnectionLost,
    };
    Q_ENUM(WriteState)

    enum class BannerSeverity
    {
        Info = 0,
        Success,
        Warning,
        Error,
    };
    Q_ENUM(BannerSeverity)

    explicit VEGAParameterController(Vehicle* vehicle, QObject* parent = nullptr);
    ~VEGAParameterController() override;

    ReadState readState() const { return _readState; }

    QString readStateLabel() const;

    QString readStatusMessage() const { return _readStatusMessage; }

    double readProgress() const { return _readProgress; }

    int expectedCount() const { return static_cast<int>(_entries.size()); }

    int loadedCount() const { return _loadedCount; }

    int missingCount() const { return static_cast<int>(_missingParameterNames.size()); }

    QStringList missingParameterNames() const { return _missingParameterNames; }

    bool writeInProgress() const { return _writeInProgress; }

    QString activeWriteParameter() const { return _pendingParamName; }

    int dirtyCount() const { return _dirtyCount; }

    bool hasDirtyParameters() const { return _dirtyCount > 0; }

    int flashDirtyCount() const { return _flashDirtyCount; }

    bool hasFlashDirtyParameters() const { return _flashDirtyCount > 0; }

    int rebootRequiredCount() const { return _rebootRequiredCount; }

    bool hasRebootRequired() const { return _rebootRequiredCount > 0; }

    bool calVolatile() const { return _calVolatile; }

    int storSeq() const { return _storSeq; }

    bool storageFallbackActive() const { return _storageFallbackActive; }

    bool storageOperationInProgress() const { return _storageOperationInProgress; }

    bool canSaveToFlash() const;

    QVariantList importPreviewItems() const { return _importPreviewItems; }

    int importChangedCount() const { return _importChangedCount; }

    int importValidCount() const { return _importValidCount; }

    int importInvalidCount() const { return _importInvalidCount; }

    QString importSummary() const { return _importSummary; }

    QString lastBannerMessage() const { return _lastBannerMessage; }

    int lastBannerSeverity() const { return _lastBannerSeverity; }

    VEGAParameterListModel* parameterModel() const { return _model; }

    VEGAParameterEntry* selectedEntry() const { return _selectedEntry; }

    QString selectedName() const { return _selectedEntry ? _selectedEntry->name() : QString(); }

    QString searchText() const { return _searchText; }

    QString categoryFilter() const { return _categoryFilter; }

    QString typeFilter() const { return _typeFilter; }

    QString editableFilter() const { return _editableFilter; }

    QString stateFilter() const { return _stateFilter; }

    QStringList availableCategories() const { return _availableCategories; }

    QStringList availableTypes() const { return _availableTypes; }

    void setSearchText(const QString& searchText);
    void setCategoryFilter(const QString& categoryFilter);
    void setTypeFilter(const QString& typeFilter);
    void setEditableFilter(const QString& editableFilter);
    void setStateFilter(const QString& stateFilter);

    Q_INVOKABLE VEGAParameterEntry* entryForName(const QString& name) const;
    Q_INVOKABLE void selectParameter(const QString& name);
    Q_INVOKABLE void setDraftText(const QString& name, const QString& text);
    Q_INVOKABLE void revertDraft(const QString& name);
    Q_INVOKABLE bool applyParameter(const QString& name);
    Q_INVOKABLE bool applyParameterValue(const QString& name, const QString& rawText);
    Q_INVOKABLE bool retryWrite(const QString& name);
    Q_INVOKABLE void refreshParameters();
    Q_INVOKABLE void clearFilters();
    Q_INVOKABLE bool saveParametersToFlash();
    Q_INVOKABLE bool resetParametersToDefaults();
    Q_INVOKABLE bool reloadParametersFromFlash();
    Q_INVOKABLE bool exportParametersToFile(const QString& filePathOrUrl) const;
    Q_INVOKABLE int previewImportFromFile(const QString& filePathOrUrl);
    Q_INVOKABLE void setImportItemSelected(int row, bool selected);
    Q_INVOKABLE bool applyImportedParameters();
    Q_INVOKABLE bool applyParameterBatch(const QVariantMap& values);
    Q_INVOKABLE void clearImportPreview();

signals:
    void stateChanged();
    void dirtyCountChanged();
    void flashStateChanged();
    void importPreviewChanged();
    void importCompleted(int appliedCount, int failedCount);
    void batchWriteCompleted(int appliedCount, int failedCount);
    void bannerChanged();
    void selectedEntryChanged();
    void filterChanged();

private slots:
    void _onParametersReadyChanged(bool ready);
    void _onMissingParametersChanged(bool missing);
    void _onLoadProgressChanged(float value);
    void _onPendingWritesChanged(bool pending);
    void _onInitialParametersRequestFailed();
    void _onFactAdded(int componentId, Fact* fact);
    void _onFactVehicleUpdated(const QVariant& value);
    void _onParamSetSuccess(int componentId, const QString& paramName);
    void _onParamSetFailure(int componentId, const QString& paramName);
    void _onLinkStateChanged();
    void _onMavlinkMessageReceived(const mavlink_message_t& message);
    void _onMavCommandResult(quint32 vehicleId, int targetComponent, int command, int ackResult, int failureCode);
    void _onArmedChanged();

private:
    void _loadMetadataCatalog();
    void _connectVehicleSignals();
    void _syncAllFromParameterManager();
    void _updateEntryFromVehicleValue(const QString& name, qint32 confirmedValue, bool fromParamSetAck = false);
    void _refreshReadSummary();
    void _setBanner(const QString& message, BannerSeverity severity);
    [[nodiscard]] bool _validateDraft(const VEGAParameterEntry* entry, const QString& text, qint32& outValue,
                                      QString& outError) const;
    [[nodiscard]] bool _validateCandidateMap(const VEGAParameterEntry* entry, qint32 candidate,
                                             const QHash<QString, qint32>* overrides, QString& outError) const;
    [[nodiscard]] bool _isLinkConnected() const;
    [[nodiscard]] int _defaultComponentId() const;
    void _restoreFactToConfirmed(const QString& name, qint32 confirmedValue);
    void _updateEntryDirtyAndValidation(VEGAParameterEntry* entry, bool clearTransientState);
    void _refreshDirtyCount();
    void _refreshFlashAndRebootState();
    void _commitFlashBaselineToConfirmed();
    void _advanceImportQueue();

    QPointer<Vehicle> _vehicle;
    VEGAParameterListModel* _model = nullptr;
    QList<VEGAParameterEntry*> _entries;
    QHash<QString, VEGAParameterEntry*> _entriesByName;
    QPointer<VEGAParameterEntry> _selectedEntry;

    QStringList _availableCategories;
    QStringList _availableTypes;

    ReadState _readState = ReadState::NotLoaded;
    QString _readStatusMessage;
    double _readProgress = 0.0;
    int _loadedCount = 0;
    int _dirtyCount = 0;
    int _flashDirtyCount = 0;
    int _rebootRequiredCount = 0;
    bool _calVolatile = true;
    int _storSeq = 0;
    bool _storageFallbackActive = false;
    bool _storageOperationInProgress = false;
    int _pendingStorageOp = -1;
    bool _initialBaselineCaptured = false;
    bool _resetFlashBaselineOnNextSync = false;
    QStringList _missingParameterNames;
    QSet<QString> _refreshPendingNames;
    bool _refreshCycleActive = false;

    QVariantList _importPreviewItems;
    int _importChangedCount = 0;
    int _importValidCount = 0;
    int _importInvalidCount = 0;
    QString _importSummary;
    QList<QPair<QString, qint32>> _importQueue;
    bool _importActive = false;
    bool _batchIsImport = true;
    QString _importPendingParamName;
    bool _importPendingSucceeded = false;
    int _importAppliedCount = 0;
    int _importFailedCount = 0;

    bool _writeInProgress = false;
    bool _suppressFactVehicleUpdate = false;
    QString _pendingParamName;
    qint32 _pendingTargetValue = 0;
    bool _pendingFailureClassified = false;
    QString _pendingStatusReason;

    QString _lastBannerMessage;
    int _lastBannerSeverity = static_cast<int>(BannerSeverity::Info);

    QString _searchText;
    QString _categoryFilter = QStringLiteral("All");
    QString _typeFilter = QStringLiteral("All");
    QString _editableFilter = QStringLiteral("All");
    QString _stateFilter = QStringLiteral("All");
};
