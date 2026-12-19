#include "VEGAParameterController.h"

#include <algorithm>
#include <array>
#include <limits>

#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QTextStream>
#include <QtCore/QUrl>

#include "Fact.h"
#include "MAVLinkLib.h"
#include "ParameterManager.h"
#include "QGCLoggingCategory.h"
#include "VEGAFirmwarePlugin.h"
#include "Vehicle.h"
#include "VehicleLinkManager.h"
#include "VehicleTypes.h"

QGC_LOGGING_CATEGORY(VEGAParameterControllerLog, "AutoPilotPlugins.VEGA.VEGAParameterController")

namespace {

constexpr const char* kVegaRamUpdatedNotice =
    "Parameter updated in firmware RAM. Save to Flash to persist across reboot.";

QString normalizeLocalPath(const QString& filePathOrUrl)
{
    const QString trimmed = filePathOrUrl.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        const QUrl url(trimmed);
        if (url.isLocalFile()) {
            return url.toLocalFile();
        }
    }
    return trimmed;
}

QString extractMavlinkParamId(const char* rawId, int maxLen)
{
    const int len = static_cast<int>(strnlen(rawId, static_cast<size_t>(maxLen)));
    return QString::fromLatin1(rawId, len);
}

QString extractStatusText(const mavlink_statustext_t& msg)
{
    const int len = static_cast<int>(strnlen(msg.text, sizeof(msg.text)));
    return QString::fromUtf8(msg.text, len).trimmed();
}

}  // namespace

VEGAParameterEntry::VEGAParameterEntry(QObject* parent)
    : QObject(parent)
{}

QString VEGAParameterEntry::storageStateLabel() const
{
    if (_readOnly) {
        return tr("Read-Only");
    }
    if (!_presentOnVehicle) {
        return tr("Missing");
    }
    if (_dirty) {
        return tr("Local Draft");
    }
    if (rebootPending()) {
        return tr("Reboot Req.");
    }
    if (flashDirty()) {
        return tr("Dirty in RAM");
    }
    if (_volatileStorage) {
        return tr("RAM-Only");
    }
    return tr("Clean");
}

QString VEGAParameterEntry::confirmedDisplayValue() const
{
    if (!_presentOnVehicle) {
        return tr("Unavailable");
    }

    return formatValueWithUnits(_confirmedValue);
}

QString VEGAParameterEntry::writeStateLabel() const
{
    switch (static_cast<VEGAParameterController::WriteState>(_writeState)) {
        case VEGAParameterController::WriteState::Loaded:
            return _presentOnVehicle ? tr("Loaded") : tr("Missing");
        case VEGAParameterController::WriteState::ModifiedLocally:
            return tr("Modified (Unsent)");
        case VEGAParameterController::WriteState::WritePending:
            return tr("Write Pending");
        case VEGAParameterController::WriteState::WriteConfirmed:
            return tr("Confirmed in RAM");
        case VEGAParameterController::WriteState::WriteRejected:
            return tr("Rejected");
        case VEGAParameterController::WriteState::WriteTimedOut:
            return tr("Timed Out");
        case VEGAParameterController::WriteState::ConnectionLost:
            return tr("Connection Lost");
    }

    return tr("Unknown");
}

QString VEGAParameterEntry::formatValueWithUnits(int value) const
{
    if (_enumLabels.contains(value)) {
        return QStringLiteral("%1 (%2)").arg(_enumLabels.value(value)).arg(value);
    }

    if (!_units.isEmpty()) {
        return QStringLiteral("%1 %2").arg(value).arg(_units);
    }

    return QString::number(value);
}

VEGAParameterListModel::VEGAParameterListModel(QObject* parent)
    : QAbstractListModel(parent)
{}

int VEGAParameterListModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid()) {
        return 0;
    }

    return static_cast<int>(_filteredEntries.size());
}

QVariant VEGAParameterListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || (index.row() < 0) || (index.row() >= _filteredEntries.size())) {
        return {};
    }

    VEGAParameterEntry* const entry = _filteredEntries.at(index.row());
    switch (role) {
        case EntryRole:
            return QVariant::fromValue(entry);
        case NameRole:
            return entry->name();
        case GroupRole:
            return entry->group();
        case ReadOnlyRole:
            return entry->readOnly();
        case DirtyRole:
            return entry->dirty();
        case WriteStateRole:
            return entry->writeState();
        default:
            return {};
    }
}

QHash<int, QByteArray> VEGAParameterListModel::roleNames() const
{
    return {
        {EntryRole, QByteArrayLiteral("entry")},      {NameRole, QByteArrayLiteral("paramName")},
        {GroupRole, QByteArrayLiteral("paramGroup")}, {ReadOnlyRole, QByteArrayLiteral("paramReadOnly")},
        {DirtyRole, QByteArrayLiteral("paramDirty")}, {WriteStateRole, QByteArrayLiteral("paramWriteState")},
    };
}

VEGAParameterEntry* VEGAParameterListModel::entryAt(int row) const
{
    if ((row < 0) || (row >= _filteredEntries.size())) {
        return nullptr;
    }

    return _filteredEntries.at(row);
}

void VEGAParameterListModel::setEntries(const QList<VEGAParameterEntry*>& entries)
{
    _allEntries = entries;
    for (VEGAParameterEntry* const entry : _allEntries) {
        connect(entry, &VEGAParameterEntry::entryChanged, this, [this, entry]() {
            if (_stateFilter != QLatin1String("All")) {
                rebuildFilter();
                return;
            }
            const int row = static_cast<int>(_filteredEntries.indexOf(entry));
            if (row >= 0) {
                const QModelIndex idx = index(row, 0);
                emit dataChanged(idx, idx);
            }
        });
    }
    rebuildFilter();
}

void VEGAParameterListModel::setFilter(const QString& searchText, const QString& categoryFilter,
                                       const QString& typeFilter, const QString& editableFilter,
                                       const QString& stateFilter)
{
    _searchText = searchText.trimmed();
    _categoryFilter = categoryFilter.isEmpty() ? QStringLiteral("All") : categoryFilter;
    _typeFilter = typeFilter.isEmpty() ? QStringLiteral("All") : typeFilter;
    _editableFilter = editableFilter.isEmpty() ? QStringLiteral("All") : editableFilter;
    _stateFilter = stateFilter.isEmpty() ? QStringLiteral("All") : stateFilter;
    rebuildFilter();
}

void VEGAParameterListModel::rebuildFilter()
{
    beginResetModel();
    _filteredEntries.clear();
    for (VEGAParameterEntry* const entry : _allEntries) {
        if (_matchesFilter(entry)) {
            _filteredEntries.append(entry);
        }
    }
    endResetModel();
    emit countChanged();
}

bool VEGAParameterListModel::_matchesFilter(const VEGAParameterEntry* entry) const
{
    if (!entry) {
        return false;
    }

    if ((_categoryFilter != QLatin1String("All")) && (entry->group() != _categoryFilter)) {
        return false;
    }

    if ((_typeFilter != QLatin1String("All")) && (entry->typeLabel() != _typeFilter)) {
        return false;
    }

    if ((_editableFilter == QLatin1String("Writable")) && entry->readOnly()) {
        return false;
    }
    if ((_editableFilter == QLatin1String("Read-Only")) && !entry->readOnly()) {
        return false;
    }

    const auto writeState = static_cast<VEGAParameterController::WriteState>(entry->writeState());
    if (_stateFilter == QLatin1String("Modified")) {
        if (!entry->dirty() && !entry->flashDirty() && !entry->isModifiedFromDefault()) {
            return false;
        }
    } else if (_stateFilter == QLatin1String("Flash Dirty")) {
        if (!entry->flashDirty() && !entry->dirty()) {
            return false;
        }
    } else if (_stateFilter == QLatin1String("Reboot Required")) {
        if (!entry->rebootPending()) {
            return false;
        }
    } else if (_stateFilter == QLatin1String("Pending / Failed")) {
        const bool isPendingOrFailed = (writeState == VEGAParameterController::WriteState::WritePending) ||
                                       (writeState == VEGAParameterController::WriteState::WriteRejected) ||
                                       (writeState == VEGAParameterController::WriteState::WriteTimedOut) ||
                                       (writeState == VEGAParameterController::WriteState::ConnectionLost);
        if (!isPendingOrFailed) {
            return false;
        }
    } else if (_stateFilter == QLatin1String("Missing")) {
        if (entry->presentOnVehicle()) {
            return false;
        }
    }

    if (!_searchText.isEmpty()) {
        const bool matches = entry->name().contains(_searchText, Qt::CaseInsensitive) ||
                             entry->shortDescription().contains(_searchText, Qt::CaseInsensitive) ||
                             entry->longDescription().contains(_searchText, Qt::CaseInsensitive) ||
                             entry->group().contains(_searchText, Qt::CaseInsensitive);
        if (!matches) {
            return false;
        }
    }

    return true;
}

VEGAParameterController::VEGAParameterController(Vehicle* vehicle, QObject* parent)
    : QObject(parent)
    , _vehicle(vehicle)
    , _model(new VEGAParameterListModel(this))
{
    _loadMetadataCatalog();
    _model->setEntries(_entries);
    if (!_entries.isEmpty()) {
        _selectedEntry = _entries.constFirst();
    }

    _connectVehicleSignals();
    _syncAllFromParameterManager();
}

VEGAParameterController::~VEGAParameterController() = default;

QString VEGAParameterController::readStateLabel() const
{
    switch (_readState) {
        case ReadState::NotLoaded:
            return tr("Not Loaded");
        case ReadState::Loading:
            return tr("Loading");
        case ReadState::Loaded:
            return tr("Loaded");
        case ReadState::PartialMissing:
            return tr("Partial / Missing");
        case ReadState::FailedTimeout:
            return tr("Read Timed Out");
        case ReadState::Disconnected:
            return tr("Disconnected");
    }

    return tr("Unknown");
}

void VEGAParameterController::setSearchText(const QString& searchText)
{
    if (_searchText != searchText) {
        _searchText = searchText;
        _model->setFilter(_searchText, _categoryFilter, _typeFilter, _editableFilter, _stateFilter);
        emit filterChanged();
    }
}

void VEGAParameterController::setCategoryFilter(const QString& categoryFilter)
{
    const QString normalized = categoryFilter.isEmpty() ? QStringLiteral("All") : categoryFilter;
    if (_categoryFilter != normalized) {
        _categoryFilter = normalized;
        _model->setFilter(_searchText, _categoryFilter, _typeFilter, _editableFilter, _stateFilter);
        emit filterChanged();
    }
}

void VEGAParameterController::setTypeFilter(const QString& typeFilter)
{
    const QString normalized = typeFilter.isEmpty() ? QStringLiteral("All") : typeFilter;
    if (_typeFilter != normalized) {
        _typeFilter = normalized;
        _model->setFilter(_searchText, _categoryFilter, _typeFilter, _editableFilter, _stateFilter);
        emit filterChanged();
    }
}

void VEGAParameterController::setEditableFilter(const QString& editableFilter)
{
    const QString normalized = editableFilter.isEmpty() ? QStringLiteral("All") : editableFilter;
    if (_editableFilter != normalized) {
        _editableFilter = normalized;
        _model->setFilter(_searchText, _categoryFilter, _typeFilter, _editableFilter, _stateFilter);
        emit filterChanged();
    }
}

void VEGAParameterController::setStateFilter(const QString& stateFilter)
{
    const QString normalized = stateFilter.isEmpty() ? QStringLiteral("All") : stateFilter;
    if (_stateFilter != normalized) {
        _stateFilter = normalized;
        _model->setFilter(_searchText, _categoryFilter, _typeFilter, _editableFilter, _stateFilter);
        emit filterChanged();
    }
}

bool VEGAParameterController::canSaveToFlash() const
{
    if (!_vehicle || !_isLinkConnected() || _vehicle->armed()) {
        return false;
    }
    if (_readState != ReadState::Loaded) {
        return false;
    }
    if (_calVolatile || _writeInProgress || _storageOperationInProgress) {
        return false;
    }
    return (_flashDirtyCount > 0) || _storageFallbackActive;
}

VEGAParameterEntry* VEGAParameterController::entryForName(const QString& name) const
{
    return _entriesByName.value(name, nullptr);
}

void VEGAParameterController::selectParameter(const QString& name)
{
    VEGAParameterEntry* const target = _entriesByName.value(name, nullptr);
    if (target && (_selectedEntry != target)) {
        _selectedEntry = target;
        emit selectedEntryChanged();
    }
}

void VEGAParameterController::setDraftText(const QString& name, const QString& text)
{
    VEGAParameterEntry* const entry = _entriesByName.value(name, nullptr);
    if (!entry) {
        return;
    }

    if (entry->_draftText == text) {
        return;
    }

    entry->_draftText = text;
    _updateEntryDirtyAndValidation(entry, true);
    emit entry->entryChanged();
}

void VEGAParameterController::revertDraft(const QString& name)
{
    VEGAParameterEntry* const entry = _entriesByName.value(name, nullptr);
    if (!entry) {
        return;
    }

    if (_writeInProgress && (_pendingParamName == name)) {
        return;
    }

    entry->_draftText = entry->_presentOnVehicle ? QString::number(entry->_confirmedValue) : QString();
    entry->_statusMessage.clear();
    _updateEntryDirtyAndValidation(entry, true);
    entry->_writeState = static_cast<int>(WriteState::Loaded);
    emit entry->entryChanged();
    _refreshDirtyCount();
}

bool VEGAParameterController::applyParameter(const QString& name)
{
    VEGAParameterEntry* const entry = _entriesByName.value(name, nullptr);
    if (!entry) {
        _setBanner(tr("Unknown VEGA parameter: %1").arg(name), BannerSeverity::Error);
        return false;
    }

    if (!_isLinkConnected()) {
        entry->_writeState = static_cast<int>(WriteState::ConnectionLost);
        entry->_statusMessage = tr("Cannot write %1: vehicle link is disconnected.").arg(name);
        emit entry->entryChanged();
        _setBanner(entry->_statusMessage, BannerSeverity::Error);
        return false;
    }

    ParameterManager* const paramMgr = _vehicle ? _vehicle->parameterManager() : nullptr;
    if (!paramMgr || !entry->_presentOnVehicle) {
        entry->_writeState = static_cast<int>(WriteState::WriteRejected);
        entry->_statusMessage = tr("Parameter %1 has not been received from the vehicle.").arg(name);
        emit entry->entryChanged();
        _setBanner(entry->_statusMessage, BannerSeverity::Error);
        return false;
    }

    if (_vehicle->armed()) {
        _setBanner(tr("Disarm before changing vehicle parameters."), BannerSeverity::Warning);
        return false;
    }

    if (_writeInProgress || paramMgr->pendingWrites()) {
        const QString blockingName = _pendingParamName.isEmpty() ? tr("another parameter") : _pendingParamName;
        _setBanner(tr("Write already in progress for %1. Wait for acknowledgement or timeout.").arg(blockingName),
                   BannerSeverity::Warning);
        return false;
    }

    qint32 targetValue = 0;
    QString validationError;
    if (!_validateDraft(entry, entry->_draftText, targetValue, validationError)) {
        entry->_draftValid = false;
        entry->_statusMessage = validationError;
        emit entry->entryChanged();
        _setBanner(validationError, BannerSeverity::Error);
        return false;
    }

    if (targetValue == entry->_confirmedValue) {
        entry->_dirty = false;
        entry->_draftValid = true;
        entry->_writeState = static_cast<int>(WriteState::Loaded);
        entry->_statusMessage = tr("Firmware RAM already holds %1.").arg(targetValue);
        emit entry->entryChanged();
        _setBanner(entry->_statusMessage, BannerSeverity::Info);
        return false;
    }

    Fact* const fact = paramMgr->getParameter(ParameterManager::defaultComponentId, name);
    if (!fact) {
        entry->_writeState = static_cast<int>(WriteState::WriteRejected);
        entry->_statusMessage = tr("Parameter %1 Fact instance is unavailable.").arg(name);
        emit entry->entryChanged();
        _setBanner(entry->_statusMessage, BannerSeverity::Error);
        return false;
    }

    _pendingParamName = name;
    _pendingTargetValue = targetValue;
    _pendingFailureClassified = false;
    _pendingStatusReason.clear();
    _writeInProgress = true;

    entry->_draftValid = true;
    entry->_writeState = static_cast<int>(WriteState::WritePending);
    entry->_statusMessage =
        tr("Sending %1 = %2 to firmware RAM; awaiting PARAM_VALUE acknowledgement...").arg(name).arg(targetValue);
    emit entry->entryChanged();
    emit stateChanged();
    _setBanner(entry->_statusMessage, BannerSeverity::Info);

    fact->setRawValue(QVariant::fromValue(targetValue));
    return true;
}

bool VEGAParameterController::applyParameterValue(const QString& name, const QString& rawText)
{
    setDraftText(name, rawText);
    return applyParameter(name);
}

bool VEGAParameterController::retryWrite(const QString& name)
{
    return applyParameter(name);
}

void VEGAParameterController::refreshParameters()
{
    if (!_isLinkConnected() || !_vehicle) {
        _readState = ReadState::Disconnected;
        _readStatusMessage = tr("Cannot refresh parameters: vehicle link is disconnected.");
        emit stateChanged();
        _setBanner(_readStatusMessage, BannerSeverity::Error);
        return;
    }

    if (_writeInProgress) {
        _setBanner(tr("Finish pending write for %1 before refreshing all parameters.").arg(_pendingParamName),
                   BannerSeverity::Warning);
        return;
    }

    ParameterManager* const paramMgr = _vehicle->parameterManager();
    if (!paramMgr) {
        return;
    }

    if (_refreshCycleActive ||
        (!paramMgr->parametersReady() && !paramMgr->parameterDownloadSkipped() && (paramMgr->loadProgress() > 0.0f))) {
        _setBanner(tr("Parameter list download already in progress."), BannerSeverity::Info);
        return;
    }

    _readState = ReadState::Loading;
    _readProgress = 0.0;
    _missingParameterNames.clear();
    _refreshPendingNames.clear();
    for (const VEGAParameterEntry* entry : _entries) {
        _refreshPendingNames.insert(entry->_name);
    }
    _refreshCycleActive = true;
    _readStatusMessage = tr("Requesting all %1 parameters from VEGA ARIES...").arg(_entries.size());
    emit stateChanged();

    paramMgr->refreshAllParameters(static_cast<uint8_t>(_defaultComponentId()));
}

bool VEGAParameterController::saveParametersToFlash()
{
    if (!canSaveToFlash()) {
        if (_vehicle && _vehicle->armed()) {
            _setBanner(tr("Disarm before saving parameters to flash."), BannerSeverity::Warning);
        } else if (_calVolatile) {
            _setBanner(tr("Flash storage is unavailable (CAL_VOLATILE = 1; U5 absent)."), BannerSeverity::Warning);
        }
        return false;
    }

    _storageOperationInProgress = true;
    _pendingStorageOp = 1;
    emit flashStateChanged();
    _setBanner(tr("Writing parameters to A/B U5 flash (MAV_CMD_PREFLIGHT_STORAGE)..."), BannerSeverity::Info);
    _vehicle->sendMavCommand(_defaultComponentId(), MAV_CMD_PREFLIGHT_STORAGE, false, 1.0f);
    return true;
}

bool VEGAParameterController::resetParametersToDefaults()
{
    if (!_vehicle || !_isLinkConnected()) {
        _setBanner(tr("Cannot reset defaults: vehicle link is disconnected."), BannerSeverity::Error);
        return false;
    }
    if (_vehicle->armed()) {
        _setBanner(tr("Disarm before resetting parameters to defaults."), BannerSeverity::Warning);
        return false;
    }
    if (_writeInProgress || _storageOperationInProgress) {
        _setBanner(tr("Wait for active parameter or storage operation to complete."), BannerSeverity::Warning);
        return false;
    }

    _storageOperationInProgress = true;
    _pendingStorageOp = 2;
    emit flashStateChanged();
    _setBanner(tr("Resetting RAM parameters to firmware defaults (flash sectors unchanged)..."), BannerSeverity::Info);
    _vehicle->sendMavCommand(_defaultComponentId(), MAV_CMD_PREFLIGHT_STORAGE, false, 2.0f);
    return true;
}

bool VEGAParameterController::reloadParametersFromFlash()
{
    if (!_vehicle || !_isLinkConnected()) {
        _setBanner(tr("Cannot reload parameters: vehicle link is disconnected."), BannerSeverity::Error);
        return false;
    }
    if (_vehicle->armed()) {
        _setBanner(tr("Disarm before reloading flash parameters."), BannerSeverity::Warning);
        return false;
    }
    if (_writeInProgress || _storageOperationInProgress) {
        _setBanner(tr("Wait for active parameter or storage operation to complete."), BannerSeverity::Warning);
        return false;
    }

    _storageOperationInProgress = true;
    _pendingStorageOp = 0;
    emit flashStateChanged();
    _setBanner(tr("Reloading parameters from active U5 flash sector..."), BannerSeverity::Info);
    _vehicle->sendMavCommand(_defaultComponentId(), MAV_CMD_PREFLIGHT_STORAGE, false, 0.0f);
    return true;
}

bool VEGAParameterController::exportParametersToFile(const QString& filePathOrUrl) const
{
    const QString localPath = normalizeLocalPath(filePathOrUrl);
    if (localPath.isEmpty()) {
        return false;
    }

    QFile outFile(localPath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }

    if (localPath.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
        QJsonArray paramsArr;
        for (const VEGAParameterEntry* entry : _entries) {
            if (!entry || !entry->_presentOnVehicle) {
                continue;
            }
            QJsonObject item;
            item.insert(QStringLiteral("index"), entry->_index);
            item.insert(QStringLiteral("name"), entry->_name);
            item.insert(QStringLiteral("value"), entry->_confirmedValue);
            item.insert(QStringLiteral("readOnly"), entry->_readOnly);
            paramsArr.append(item);
        }
        QJsonObject rootObj;
        rootObj.insert(QStringLiteral("format"), QStringLiteral("vega-aries-params-v1"));
        rootObj.insert(QStringLiteral("exportedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        rootObj.insert(QStringLiteral("storSeq"), _storSeq);
        rootObj.insert(QStringLiteral("calVolatile"), _calVolatile);
        rootObj.insert(QStringLiteral("parameters"), paramsArr);
        const QByteArray jsonBytes = QJsonDocument(rootObj).toJson(QJsonDocument::Indented);
        return outFile.write(jsonBytes) == jsonBytes.size();
    }

    const int sysId = _vehicle ? _vehicle->id() : 1;
    const int compId = _defaultComponentId();
    QTextStream out(&outFile);
    out << "# Onboard parameters for Vehicle " << sysId << " (VEGA ARIES, " << _loadedCount << " loaded)\n";
    out << "# Vehicle-Id\tComponent-Id\tName\tValue\tType\n";
    for (const VEGAParameterEntry* entry : _entries) {
        if (!entry || !entry->_presentOnVehicle) {
            continue;
        }
        out << sysId << '\t' << compId << '\t' << entry->_name << '\t' << entry->_confirmedValue << '\t'
            << static_cast<int>(MAV_PARAM_TYPE_INT32) << '\n';
    }
    return true;
}

int VEGAParameterController::previewImportFromFile(const QString& filePathOrUrl)
{
    clearImportPreview();

    const QString localPath = normalizeLocalPath(filePathOrUrl);
    if (localPath.isEmpty()) {
        _importSummary = tr("No parameter file selected.");
        emit importPreviewChanged();
        return 0;
    }

    QFile inFile(localPath);
    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        _importSummary = tr("Unable to open %1.").arg(localPath);
        emit importPreviewChanged();
        return 0;
    }

    const QByteArray raw = inFile.readAll();
    QList<QPair<QString, QString>> parsedPairs;

    if (localPath.endsWith(QLatin1String(".json"), Qt::CaseInsensitive) || raw.trimmed().startsWith('{')) {
        QJsonParseError jsonErr{};
        const QJsonDocument doc = QJsonDocument::fromJson(raw, &jsonErr);
        if (jsonErr.error != QJsonParseError::NoError || !doc.isObject()) {
            _importSummary = tr("Invalid JSON parameter file: %1").arg(jsonErr.errorString());
            emit importPreviewChanged();
            return 0;
        }
        const QJsonObject rootObj = doc.object();
        const QJsonValue paramsVal = rootObj.value(QStringLiteral("parameters"));
        if (paramsVal.isArray()) {
            for (const QJsonValue& val : paramsVal.toArray()) {
                const QJsonObject obj = val.toObject();
                const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
                if (!name.isEmpty() && obj.contains(QStringLiteral("value"))) {
                    parsedPairs.append({name, QString::number(obj.value(QStringLiteral("value")).toInteger())});
                }
            }
        } else {
            for (auto it = rootObj.constBegin(); it != rootObj.constEnd(); ++it) {
                if (it.value().isDouble()) {
                    parsedPairs.append({it.key().trimmed(), QString::number(it.value().toInteger())});
                }
            }
        }
    } else {
        const QString content = QString::fromUtf8(raw);
        const QStringList lines = content.split(QLatin1Char('\n'));
        for (const QString& rawLine : lines) {
            const QString line = rawLine.trimmed();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
                continue;
            }
            const QStringList cols = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
            if (cols.size() >= 4) {
                parsedPairs.append({cols.at(2), cols.at(3)});
            } else if (cols.size() == 2) {
                parsedPairs.append({cols.at(0), cols.at(1)});
            }
        }
    }

    QHash<QString, qint32> candidateMap;
    for (const auto& [name, valStr] : parsedPairs) {
        if (const VEGAParameterEntry* const entry = _entriesByName.value(name, nullptr)) {
            if (!entry->_readOnly) {
                bool ok = false;
                const qlonglong parsed = valStr.toLongLong(&ok, 10);
                if (ok && (parsed >= std::numeric_limits<qint32>::min()) &&
                    (parsed <= std::numeric_limits<qint32>::max())) {
                    candidateMap.insert(name, static_cast<qint32>(parsed));
                }
            }
        }
    }

    int changedCount = 0;
    int validCount = 0;
    int invalidCount = 0;
    QVariantList preview;

    for (const auto& [name, rawVal] : parsedPairs) {
        const VEGAParameterEntry* const entry = _entriesByName.value(name, nullptr);
        if (!entry || entry->_readOnly || !entry->_presentOnVehicle) {
            continue;
        }

        bool ok = false;
        const qlonglong parsed = rawVal.toLongLong(&ok, 10);
        qint32 targetVal = ok ? static_cast<qint32>(parsed) : 0;
        QString validationError;
        bool isValid = ok && (parsed >= std::numeric_limits<qint32>::min()) &&
                       (parsed <= std::numeric_limits<qint32>::max()) &&
                       _validateCandidateMap(entry, targetVal, &candidateMap, validationError);
        if (!ok) {
            validationError = tr("Non-integer import value '%1'").arg(rawVal);
        }

        const bool changed = !isValid || (targetVal != entry->_confirmedValue);
        if (!changed) {
            continue;
        }

        ++changedCount;
        if (isValid) {
            ++validCount;
        } else {
            ++invalidCount;
        }

        QVariantMap item;
        item.insert(QStringLiteral("name"), entry->_name);
        item.insert(QStringLiteral("currentValue"), entry->_confirmedValue);
        item.insert(QStringLiteral("targetValue"), targetVal);
        item.insert(QStringLiteral("currentDisplay"), entry->confirmedDisplayValue());
        item.insert(QStringLiteral("targetDisplay"), isValid ? entry->formatValueWithUnits(targetVal) : rawVal);
        item.insert(QStringLiteral("valid"), isValid);
        item.insert(QStringLiteral("error"), validationError);
        item.insert(QStringLiteral("selected"), isValid);
        item.insert(QStringLiteral("rebootRequired"), entry->_rebootRequired);
        preview.append(item);
    }

    _importPreviewItems = preview;
    _importChangedCount = changedCount;
    _importValidCount = validCount;
    _importInvalidCount = invalidCount;
    _importSummary =
        (changedCount == 0)
            ? tr("All writable parameters already match the selected file.")
            : tr("%1 difference(s): %2 valid, %3 rejected.").arg(changedCount).arg(validCount).arg(invalidCount);
    emit importPreviewChanged();
    return changedCount;
}

void VEGAParameterController::setImportItemSelected(int row, bool selected)
{
    if ((row < 0) || (row >= _importPreviewItems.size())) {
        return;
    }
    QVariantMap item = _importPreviewItems.at(row).toMap();
    if (!item.value(QStringLiteral("valid")).toBool()) {
        return;
    }
    item.insert(QStringLiteral("selected"), selected);
    _importPreviewItems[row] = item;
    emit importPreviewChanged();
}

bool VEGAParameterController::applyImportedParameters()
{
    if (_importActive || _writeInProgress || _storageOperationInProgress) {
        _setBanner(tr("Wait for active parameter or storage operation to complete."), BannerSeverity::Warning);
        return false;
    }
    if (!_isLinkConnected() || !_vehicle || _vehicle->armed()) {
        _setBanner(tr("Vehicle must be connected and disarmed to apply imported parameters."), BannerSeverity::Warning);
        return false;
    }

    _importQueue.clear();
    for (const QVariant& itemVar : _importPreviewItems) {
        const QVariantMap item = itemVar.toMap();
        if (item.value(QStringLiteral("valid")).toBool() && item.value(QStringLiteral("selected")).toBool()) {
            _importQueue.append({item.value(QStringLiteral("name")).toString(),
                                 static_cast<qint32>(item.value(QStringLiteral("targetValue")).toInt())});
        }
    }

    if (_importQueue.isEmpty()) {
        _setBanner(tr("No valid differences selected to apply."), BannerSeverity::Info);
        return false;
    }

    _importActive = true;
    _batchIsImport = true;
    _importAppliedCount = 0;
    _importFailedCount = 0;
    _advanceImportQueue();
    return true;
}

bool VEGAParameterController::applyParameterBatch(const QVariantMap& values)
{
    if (_importActive || _writeInProgress || _storageOperationInProgress) {
        _setBanner(tr("Wait for active parameter or storage operation to complete."), BannerSeverity::Warning);
        return false;
    }
    if (!_isLinkConnected() || !_vehicle || _vehicle->armed()) {
        _setBanner(tr("Vehicle must be connected and disarmed to apply parameter updates."), BannerSeverity::Warning);
        return false;
    }

    QHash<QString, qint32> overrides;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        overrides.insert(it.key(), static_cast<qint32>(it.value().toInt()));
    }

    QList<QPair<QString, qint32>> batch;
    for (const VEGAParameterEntry* entry : _entries) {
        if (!entry || !overrides.contains(entry->_name)) {
            continue;
        }
        const qint32 targetValue = overrides.value(entry->_name);
        if (entry->_presentOnVehicle && (entry->_confirmedValue == targetValue)) {
            continue;
        }
        QString validationError;
        if (!_validateCandidateMap(entry, targetValue, &overrides, validationError)) {
            _setBanner(validationError, BannerSeverity::Error);
            return false;
        }
        batch.append({entry->_name, targetValue});
    }

    if (batch.isEmpty()) {
        _setBanner(tr("Firmware RAM already matches the requested values."), BannerSeverity::Info);
        emit batchWriteCompleted(0, 0);
        return true;
    }

    _importQueue = std::move(batch);
    _importActive = true;
    _batchIsImport = false;
    _importAppliedCount = 0;
    _importFailedCount = 0;
    _advanceImportQueue();
    return true;
}

void VEGAParameterController::clearImportPreview()
{
    if (_importPreviewItems.isEmpty() && (_importChangedCount == 0) && _importSummary.isEmpty()) {
        return;
    }
    _importPreviewItems.clear();
    _importChangedCount = 0;
    _importValidCount = 0;
    _importInvalidCount = 0;
    _importSummary.clear();
    emit importPreviewChanged();
}

void VEGAParameterController::clearFilters()
{
    const bool anyChanged = !_searchText.isEmpty() || (_categoryFilter != QLatin1String("All")) ||
                            (_typeFilter != QLatin1String("All")) || (_editableFilter != QLatin1String("All")) ||
                            (_stateFilter != QLatin1String("All"));

    _searchText.clear();
    _categoryFilter = QStringLiteral("All");
    _typeFilter = QStringLiteral("All");
    _editableFilter = QStringLiteral("All");
    _stateFilter = QStringLiteral("All");
    _model->setFilter(_searchText, _categoryFilter, _typeFilter, _editableFilter, _stateFilter);
    if (anyChanged) {
        emit filterChanged();
    }
}

void VEGAParameterController::_onParametersReadyChanged(bool ready)
{
    if (ready) {
        _syncAllFromParameterManager();
    } else if (_isLinkConnected()) {
        _readState = ReadState::Loading;
        _refreshReadSummary();
    }
}

void VEGAParameterController::_onMissingParametersChanged(bool missing)
{
    Q_UNUSED(missing);
    _syncAllFromParameterManager();
}

void VEGAParameterController::_onLoadProgressChanged(float value)
{
    _readProgress = static_cast<double>(value);
    if ((value > 0.0f) && (_readState != ReadState::Loaded) && (_readState != ReadState::PartialMissing)) {
        _readState = ReadState::Loading;
        emit stateChanged();
        return;
    }

    ParameterManager* const paramMgr = _vehicle ? _vehicle->parameterManager() : nullptr;
    if ((value <= 0.0f) && (_readState == ReadState::Loading) && paramMgr && paramMgr->parametersReady()) {
        _refreshCycleActive = false;
        _refreshPendingNames.clear();
        _syncAllFromParameterManager();
        return;
    }

    emit stateChanged();
}

void VEGAParameterController::_onPendingWritesChanged(bool pending)
{
    const bool prev = _writeInProgress;
    _writeInProgress = pending || (!_pendingParamName.isEmpty() && !_pendingFailureClassified);
    if (!pending && !_pendingParamName.isEmpty() && _pendingFailureClassified) {
        _pendingParamName.clear();
        _pendingFailureClassified = false;
        _pendingStatusReason.clear();
        _writeInProgress = false;
    }
    if (prev != _writeInProgress) {
        emit stateChanged();
    }
    if (!pending && _importActive && !_importPendingParamName.isEmpty()) {
        _importPendingParamName.clear();
        if (_importPendingSucceeded) {
            ++_importAppliedCount;
        } else {
            ++_importFailedCount;
        }
        _importPendingSucceeded = false;
        _advanceImportQueue();
    }
}

void VEGAParameterController::_onInitialParametersRequestFailed()
{
    _readState = _isLinkConnected() ? ReadState::FailedTimeout : ReadState::Disconnected;
    _readProgress = 0.0;
    _readStatusMessage = (_readState == ReadState::Disconnected)
                             ? tr("Connection lost before parameter table could be downloaded.")
                             : tr("Timed out waiting for VEGA ARIES PARAM_REQUEST_LIST response.");
    _refreshReadSummary();
    _setBanner(_readStatusMessage, BannerSeverity::Error);
}

void VEGAParameterController::_onFactAdded(int componentId, Fact* fact)
{
    if ((componentId != _defaultComponentId()) || !fact) {
        return;
    }

    const QString name = fact->name();
    if (!_entriesByName.contains(name)) {
        return;
    }

    connect(fact, &Fact::vehicleUpdated, this, &VEGAParameterController::_onFactVehicleUpdated, Qt::UniqueConnection);

    _updateEntryFromVehicleValue(name, fact->rawValue().toInt());
    _refreshReadSummary();
}

void VEGAParameterController::_onFactVehicleUpdated(const QVariant& value)
{
    if (_suppressFactVehicleUpdate) {
        return;
    }

    auto* const fact = qobject_cast<Fact*>(sender());
    if (!fact) {
        return;
    }

    const QString name = fact->name();
    if (_entriesByName.contains(name)) {
        _updateEntryFromVehicleValue(name, value.toInt());
    }
}

void VEGAParameterController::_onParamSetSuccess(int componentId, const QString& paramName)
{
    if (componentId != _defaultComponentId()) {
        return;
    }

    if (_importActive && (_importPendingParamName == paramName)) {
        _importPendingSucceeded = true;
    }
    if (!_pendingParamName.isEmpty() && (_pendingParamName == paramName)) {
        _updateEntryFromVehicleValue(paramName, _pendingTargetValue, true);
    }
}

void VEGAParameterController::_onParamSetFailure(int componentId, const QString& paramName)
{
    if (componentId != _defaultComponentId()) {
        return;
    }

    if (_importActive && (_importPendingParamName == paramName)) {
        _importPendingSucceeded = false;
    }

    VEGAParameterEntry* const entry = _entriesByName.value(paramName, nullptr);
    if (entry) {
        _restoreFactToConfirmed(paramName, entry->_confirmedValue);
    }

    if (_pendingParamName == paramName) {
        if (entry && !_pendingFailureClassified) {
            if (!_isLinkConnected()) {
                entry->_writeState = static_cast<int>(WriteState::ConnectionLost);
                entry->_statusMessage = tr("Connection lost before firmware acknowledged write for %1.").arg(paramName);
            } else {
                entry->_writeState = static_cast<int>(WriteState::WriteTimedOut);
                entry->_statusMessage =
                    tr("Timed out waiting for PARAM_VALUE acknowledgement for %1. Firmware RAM remains %2.")
                        .arg(paramName)
                        .arg(entry->_confirmedValue);
            }
            emit entry->entryChanged();
            _setBanner(entry->_statusMessage, BannerSeverity::Error);
        }

        _pendingParamName.clear();
        _pendingFailureClassified = false;
        _pendingStatusReason.clear();
    }

    ParameterManager* const paramMgr = _vehicle ? _vehicle->parameterManager() : nullptr;
    _writeInProgress = paramMgr ? paramMgr->pendingWrites() : false;
    emit stateChanged();
    emit flashStateChanged();
}

void VEGAParameterController::_advanceImportQueue()
{
    if (!_importActive) {
        return;
    }

    while (!_importQueue.isEmpty()) {
        const auto [paramName, targetValue] = _importQueue.takeFirst();
        _importPendingParamName = paramName;
        _importPendingSucceeded = false;
        if (applyParameterValue(paramName, QString::number(targetValue))) {
            return;
        }
        _importPendingParamName.clear();
        ++_importFailedCount;
    }

    _importActive = false;
    const int applied = _importAppliedCount;
    const int failed = _importFailedCount;
    const bool wasImport = _batchIsImport;
    _batchIsImport = true;
    _setBanner(tr("%1 complete: %2 applied to RAM, %3 failed.")
                   .arg(wasImport ? tr("Import") : tr("Batch update"))
                   .arg(applied)
                   .arg(failed),
               failed > 0 ? BannerSeverity::Warning : BannerSeverity::Success);
    if (wasImport) {
        clearImportPreview();
        emit importCompleted(applied, failed);
    } else {
        emit batchWriteCompleted(applied, failed);
    }
}

void VEGAParameterController::_onLinkStateChanged()
{
    if (_isLinkConnected()) {
        return;
    }

    if (_readState == ReadState::Loading || _readState == ReadState::NotLoaded) {
        _readState = ReadState::Disconnected;
        _readStatusMessage = tr("Connection lost while reading parameters from VEGA ARIES.");
        _setBanner(_readStatusMessage, BannerSeverity::Error);
    }

    if (!_pendingParamName.isEmpty()) {
        if (VEGAParameterEntry* const entry = _entriesByName.value(_pendingParamName, nullptr)) {
            _restoreFactToConfirmed(_pendingParamName, entry->_confirmedValue);
            entry->_writeState = static_cast<int>(WriteState::ConnectionLost);
            entry->_statusMessage =
                tr("Connection lost while writing %1. Firmware RAM confirmation unavailable.").arg(_pendingParamName);
            emit entry->entryChanged();
            _setBanner(entry->_statusMessage, BannerSeverity::Error);
        }
        _pendingParamName.clear();
        _pendingFailureClassified = false;
        _pendingStatusReason.clear();
        _writeInProgress = false;
    }
    _importQueue.clear();
    _importActive = false;
    _importPendingParamName.clear();
    _importPendingSucceeded = false;
    if (_storageOperationInProgress) {
        _storageOperationInProgress = false;
        _pendingStorageOp = -1;
        emit flashStateChanged();
    }

    emit stateChanged();
}

void VEGAParameterController::_onArmedChanged()
{
    emit flashStateChanged();
}

void VEGAParameterController::_onMavCommandResult(quint32 vehicleId, int targetComponent, int command, int ackResult,
                                                  int failureCode)
{
    Q_UNUSED(targetComponent);
    if (!_vehicle || (vehicleId != static_cast<quint32>(_vehicle->id())) || (command != MAV_CMD_PREFLIGHT_STORAGE) ||
        !_storageOperationInProgress) {
        return;
    }

    const int op = _pendingStorageOp;
    _storageOperationInProgress = false;
    _pendingStorageOp = -1;

    const bool commOk = (static_cast<VehicleTypes::MavCmdResultFailureCode_t>(failureCode) ==
                         VehicleTypes::MavCmdResultCommandResultOnly) &&
                        (static_cast<MAV_RESULT>(ackResult) == MAV_RESULT_ACCEPTED);

    if (!commOk) {
        const QString reason = (static_cast<VehicleTypes::MavCmdResultFailureCode_t>(failureCode) ==
                                VehicleTypes::MavCmdResultFailureNoResponseToCommand)
                                   ? tr("Timed out waiting for MAV_CMD_PREFLIGHT_STORAGE acknowledgement.")
                                   : tr("PREFLIGHT_STORAGE rejected (%1).").arg(QString::number(ackResult));
        _setBanner(reason, BannerSeverity::Error);
        emit flashStateChanged();
        return;
    }

    if (op == 1) {
        _commitFlashBaselineToConfirmed();
        _storageFallbackActive = false;
        if (ParameterManager* const paramMgr = _vehicle->parameterManager()) {
            paramMgr->refreshParameter(ParameterManager::defaultComponentId, QStringLiteral("STOR_SEQ"));
        }
        _setBanner(tr("Parameters committed to A/B U5 flash. Verifying STOR_SEQ..."), BannerSeverity::Success);
    } else if (op == 2) {
        _setBanner(tr("RAM parameters reset to firmware defaults. Flash sectors unchanged."), BannerSeverity::Info);
        refreshParameters();
    } else if (op == 0) {
        _resetFlashBaselineOnNextSync = true;
        _setBanner(tr("Flash parameters reloaded into RAM."), BannerSeverity::Success);
        refreshParameters();
    }

    _refreshFlashAndRebootState();
}

void VEGAParameterController::_onMavlinkMessageReceived(const mavlink_message_t& message)
{
    if (!_vehicle || (message.sysid != _vehicle->id())) {
        return;
    }

    if (message.msgid == MAVLINK_MSG_ID_PARAM_VALUE) {
        if (message.compid != static_cast<uint8_t>(_defaultComponentId())) {
            return;
        }

        mavlink_param_value_t paramValue{};
        mavlink_msg_param_value_decode(&message, &paramValue);
        const QString paramName =
            extractMavlinkParamId(paramValue.param_id, MAVLINK_MSG_PARAM_VALUE_FIELD_PARAM_ID_LEN);
        VEGAParameterEntry* const entry = _entriesByName.value(paramName, nullptr);
        if (!entry) {
            return;
        }

        if (paramValue.param_type != MAV_PARAM_TYPE_INT32) {
            if (_pendingParamName == paramName) {
                _pendingFailureClassified = true;
                _pendingStatusReason = tr("Firmware returned unexpected parameter type (%1 instead of Int32) for %2.")
                                           .arg(paramValue.param_type)
                                           .arg(paramName);
                entry->_writeState = static_cast<int>(WriteState::WriteRejected);
                entry->_statusMessage = _pendingStatusReason;
                _restoreFactToConfirmed(paramName, entry->_confirmedValue);
                emit entry->entryChanged();
                _setBanner(_pendingStatusReason, BannerSeverity::Error);
            }
            return;
        }

        mavlink_param_union_t valueUnion{};
        valueUnion.param_float = paramValue.param_value;
        const qint32 incomingInt = valueUnion.param_int32;

        if (_pendingParamName == paramName) {
            if (incomingInt == _pendingTargetValue) {
                if (_importActive && (_importPendingParamName == paramName)) {
                    _importPendingSucceeded = true;
                }
                _updateEntryFromVehicleValue(paramName, incomingInt, true);
            } else {
                _pendingFailureClassified = true;
                entry->_presentOnVehicle = true;
                entry->_confirmedValue = incomingInt;
                if (_pendingStatusReason.isEmpty()) {
                    _pendingStatusReason = tr("Firmware rejected %1 = %2; active RAM value remains %3.")
                                               .arg(paramName)
                                               .arg(_pendingTargetValue)
                                               .arg(incomingInt);
                }
                entry->_writeState = static_cast<int>(WriteState::WriteRejected);
                entry->_statusMessage = _pendingStatusReason;
                _updateEntryDirtyAndValidation(entry, false);
                _restoreFactToConfirmed(paramName, incomingInt);
                emit entry->entryChanged();
                _setBanner(_pendingStatusReason, BannerSeverity::Error);
            }
        } else {
            _updateEntryFromVehicleValue(paramName, incomingInt, false);
        }
        return;
    }

    if (message.msgid == MAVLINK_MSG_ID_PARAM_ERROR) {
        if (message.compid != static_cast<uint8_t>(_defaultComponentId())) {
            return;
        }
        mavlink_param_error_t paramError{};
        mavlink_msg_param_error_decode(&message, &paramError);
        const QString paramName =
            extractMavlinkParamId(paramError.param_id, MAVLINK_MSG_PARAM_ERROR_FIELD_PARAM_ID_LEN);
        if (!_pendingParamName.isEmpty() && (_pendingParamName == paramName)) {
            VEGAParameterEntry* const entry = _entriesByName.value(paramName, nullptr);
            _pendingFailureClassified = true;
            _pendingStatusReason =
                tr("Firmware rejected %1 (MAV_PARAM_ERROR %2).").arg(paramName).arg(paramError.error);
            if (entry) {
                entry->_writeState = static_cast<int>(WriteState::WriteRejected);
                entry->_statusMessage = _pendingStatusReason;
                _restoreFactToConfirmed(paramName, entry->_confirmedValue);
                emit entry->entryChanged();
            }
            _setBanner(_pendingStatusReason, BannerSeverity::Error);
        }
        return;
    }

    if (message.msgid == MAVLINK_MSG_ID_STATUSTEXT) {
        mavlink_statustext_t status{};
        mavlink_msg_statustext_decode(&message, &status);
        const QString text = extractStatusText(status);
        if (text.isEmpty()) {
            return;
        }

        if (!_pendingParamName.isEmpty() && text.contains(QLatin1String("rejected"), Qt::CaseInsensitive)) {
            _pendingFailureClassified = true;
            _pendingStatusReason = text;
            if (VEGAParameterEntry* const entry = _entriesByName.value(_pendingParamName, nullptr)) {
                entry->_writeState = static_cast<int>(WriteState::WriteRejected);
                entry->_statusMessage = text;
                _restoreFactToConfirmed(_pendingParamName, entry->_confirmedValue);
                emit entry->entryChanged();
            }
            _setBanner(text, BannerSeverity::Error);
        }
        return;
    }

    if (message.msgid == MAVLINK_MSG_ID_NAMED_VALUE_INT) {
        mavlink_named_value_int_t nvi{};
        mavlink_msg_named_value_int_decode(&message, &nvi);
        const QString name = extractMavlinkParamId(nvi.name, sizeof(nvi.name));
        if (name == QLatin1String("PREARM_MSK")) {
            const bool nextFallback = (static_cast<quint32>(nvi.value) & 0x0800U) != 0U;
            if (_storageFallbackActive != nextFallback) {
                _storageFallbackActive = nextFallback;
                emit flashStateChanged();
            }
        }
    }
}

void VEGAParameterController::_loadMetadataCatalog()
{
    QFile file(QStringLiteral(":/FirmwarePlugin/VEGA/VEGAParameterFactMetaData.json"));
    if (!file.open(QFile::ReadOnly)) {
        qCWarning(VEGAParameterControllerLog) << "Failed to open VEGA metadata JSON:" << file.fileName();
        return;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        qCWarning(VEGAParameterControllerLog) << "Failed to parse VEGA metadata JSON:" << parseError.errorString();
        return;
    }

    _availableCategories = {QStringLiteral("All")};
    _availableTypes = {QStringLiteral("All")};

    const QJsonArray params = doc.object().value(QStringLiteral("parameters")).toArray();
    for (int i = 0; i < params.size(); ++i) {
        const QJsonObject obj = params.at(i).toObject();
        const QString name = obj.value(QStringLiteral("name")).toString();
        if (name.isEmpty()) {
            continue;
        }

        auto* const entry = new VEGAParameterEntry(this);
        entry->_name = name;
        entry->_group = obj.value(QStringLiteral("group")).toString(QStringLiteral("General"));
        entry->_index = i;
        entry->_typeLabel = obj.value(QStringLiteral("type")).toString(QStringLiteral("Int32"));
        entry->_units = obj.value(QStringLiteral("units")).toString();
        entry->_shortDescription = obj.value(QStringLiteral("shortDesc")).toString();
        entry->_longDescription = obj.value(QStringLiteral("longDesc")).toString(entry->_shortDescription);
        entry->_defaultValue = static_cast<qint32>(obj.value(QStringLiteral("default")).toInteger());
        entry->_minValue = static_cast<qint32>(obj.value(QStringLiteral("min")).toInteger(entry->_defaultValue));
        entry->_maxValue = static_cast<qint32>(obj.value(QStringLiteral("max")).toInteger(entry->_defaultValue));
        const bool equalRangeConstant =
            (entry->_minValue == entry->_maxValue) && (name != QLatin1String("FRAME_CLASS"));
        entry->_readOnly = obj.value(QStringLiteral("readOnly")).toBool(false) || equalRangeConstant;
        entry->_rebootRequired = obj.value(QStringLiteral("rebootRequired")).toBool(false);
        entry->_volatileStorage = obj.value(QStringLiteral("volatile")).toBool(true);
        entry->_confirmedValue = entry->_defaultValue;

        QJsonArray enumValues = obj.value(QStringLiteral("values")).toArray();
        if (enumValues.isEmpty()) {
            enumValues = obj.value(QStringLiteral("enumValues")).toArray();
        }
        for (const QJsonValue& enumItem : enumValues) {
            const QJsonObject enumObj = enumItem.toObject();
            const int enumVal = static_cast<int>(enumObj.value(QStringLiteral("value")).toInteger());
            const QString enumDesc = enumObj.value(QStringLiteral("description")).toString();
            entry->_enumLabels.insert(enumVal, enumDesc);
            entry->_enumOptions.append(QVariantMap{
                {QStringLiteral("value"), enumVal},
                {QStringLiteral("label"), enumDesc},
            });
        }

        if (!_availableCategories.contains(entry->_group)) {
            _availableCategories.append(entry->_group);
        }
        if (!_availableTypes.contains(entry->_typeLabel)) {
            _availableTypes.append(entry->_typeLabel);
        }

        _entries.append(entry);
        _entriesByName.insert(name, entry);
    }
}

void VEGAParameterController::_connectVehicleSignals()
{
    if (!_vehicle) {
        _readState = ReadState::Disconnected;
        return;
    }

    if (ParameterManager* const paramMgr = _vehicle->parameterManager()) {
        connect(paramMgr, &ParameterManager::parametersReadyChanged, this,
                &VEGAParameterController::_onParametersReadyChanged);
        connect(paramMgr, &ParameterManager::missingParametersChanged, this,
                &VEGAParameterController::_onMissingParametersChanged);
        connect(paramMgr, &ParameterManager::loadProgressChanged, this,
                &VEGAParameterController::_onLoadProgressChanged);
        connect(paramMgr, &ParameterManager::pendingWritesChanged, this,
                &VEGAParameterController::_onPendingWritesChanged);
        connect(paramMgr, &ParameterManager::initialParametersRequestFailed, this,
                &VEGAParameterController::_onInitialParametersRequestFailed);
        connect(paramMgr, &ParameterManager::factAdded, this, &VEGAParameterController::_onFactAdded);
        connect(paramMgr, &ParameterManager::_paramSetSuccess, this, &VEGAParameterController::_onParamSetSuccess);
        connect(paramMgr, &ParameterManager::_paramSetFailure, this, &VEGAParameterController::_onParamSetFailure);
    }

    if (VehicleLinkManager* const linkMgr = _vehicle->vehicleLinkManager()) {
        connect(linkMgr, &VehicleLinkManager::communicationLostChanged, this,
                &VEGAParameterController::_onLinkStateChanged);
        connect(linkMgr, &VehicleLinkManager::primaryLinkChanged, this, &VEGAParameterController::_onLinkStateChanged);
    }

    connect(_vehicle, &Vehicle::mavlinkMessageReceived, this, &VEGAParameterController::_onMavlinkMessageReceived);
    connect(_vehicle, &Vehicle::mavCommandResult, this, &VEGAParameterController::_onMavCommandResult);
    connect(_vehicle, &Vehicle::armedChanged, this, &VEGAParameterController::_onArmedChanged);
}

void VEGAParameterController::_syncAllFromParameterManager()
{
    ParameterManager* const paramMgr = _vehicle ? _vehicle->parameterManager() : nullptr;
    if (!paramMgr) {
        _refreshReadSummary();
        return;
    }

    for (VEGAParameterEntry* const entry : _entries) {
        if (paramMgr->parameterExists(ParameterManager::defaultComponentId, entry->_name)) {
            Fact* const fact = paramMgr->getParameter(ParameterManager::defaultComponentId, entry->_name);
            if (fact) {
                connect(fact, &Fact::vehicleUpdated, this, &VEGAParameterController::_onFactVehicleUpdated,
                        Qt::UniqueConnection);
                const qint32 factVal = fact->rawValue().toInt();
                if (!entry->_presentOnVehicle || (entry->_confirmedValue != factVal)) {
                    _updateEntryFromVehicleValue(entry->_name, factVal);
                }
            }
        }
    }

    if (paramMgr->parametersReady() && !_initialBaselineCaptured) {
        _initialBaselineCaptured = true;
        _commitFlashBaselineToConfirmed();
        for (VEGAParameterEntry* const entry : _entries) {
            if (entry && entry->_presentOnVehicle) {
                const bool wasRebootPending = entry->rebootPending();
                entry->_bootedValue = entry->_confirmedValue;
                entry->_bootBaselineInit = true;
                if (wasRebootPending) {
                    emit entry->entryChanged();
                }
            }
        }
    }

    _refreshReadSummary();
    _refreshFlashAndRebootState();
}

void VEGAParameterController::_updateEntryFromVehicleValue(const QString& name, qint32 confirmedValue,
                                                           bool fromParamSetAck)
{
    VEGAParameterEntry* const entry = _entriesByName.value(name, nullptr);
    if (!entry) {
        return;
    }

    const bool wasDirty = entry->_dirty;
    const bool valueChanged = !entry->_presentOnVehicle || (entry->_confirmedValue != confirmedValue);
    const int prevWriteState = entry->_writeState;
    const bool isFailureState = (prevWriteState == static_cast<int>(WriteState::WriteRejected)) ||
                                (prevWriteState == static_cast<int>(WriteState::WriteTimedOut)) ||
                                (prevWriteState == static_cast<int>(WriteState::ConnectionLost));
    const bool firstPresence = !entry->_presentOnVehicle;
    entry->_presentOnVehicle = true;
    entry->_confirmedValue = confirmedValue;
    if (firstPresence || _resetFlashBaselineOnNextSync) {
        entry->_flashValue = confirmedValue;
        entry->_flashBaselineInit = true;
    }
    if (!entry->_bootBaselineInit) {
        entry->_bootedValue = confirmedValue;
        entry->_bootBaselineInit = true;
    }
    if (_refreshCycleActive) {
        _refreshPendingNames.remove(name);
        if (_refreshPendingNames.isEmpty()) {
            _refreshCycleActive = false;
            _resetFlashBaselineOnNextSync = false;
        }
    }

    if (fromParamSetAck) {
        _pendingParamName.clear();
        _pendingFailureClassified = false;
        _pendingStatusReason.clear();
        entry->_draftText = QString::number(confirmedValue);
        entry->_dirty = false;
        entry->_draftValid = true;
        entry->_writeState = static_cast<int>(WriteState::WriteConfirmed);
        entry->_statusMessage = tr(kVegaRamUpdatedNotice);
        _setBanner(entry->_statusMessage, BannerSeverity::Success);

        ParameterManager* const paramMgr = _vehicle ? _vehicle->parameterManager() : nullptr;
        _writeInProgress = paramMgr ? paramMgr->pendingWrites() : false;
        emit entry->entryChanged();
        _refreshDirtyCount();
        _refreshFlashAndRebootState();
        _refreshReadSummary();
        return;
    }

    if (isFailureState && !valueChanged) {
        return;
    }

    if (!wasDirty || (entry->_draftText.trimmed().toLongLong() == static_cast<qlonglong>(confirmedValue))) {
        entry->_draftText = QString::number(confirmedValue);
        entry->_draftValid = true;
        entry->_dirty = false;
        if (entry->_writeState == static_cast<int>(WriteState::WriteConfirmed)) {
            if (valueChanged) {
                entry->_writeState = static_cast<int>(WriteState::Loaded);
                entry->_statusMessage = tr("Received late/unsolicited firmware RAM update: %1.").arg(confirmedValue);
            }
        } else if (entry->_writeState != static_cast<int>(WriteState::WritePending)) {
            entry->_writeState = static_cast<int>(WriteState::Loaded);
            if (isFailureState && valueChanged) {
                entry->_statusMessage = tr("Received late/unsolicited firmware RAM update: %1.").arg(confirmedValue);
            } else if (valueChanged) {
                entry->_statusMessage.clear();
            }
        }
    } else {
        // An unsolicited/late PARAM_VALUE arrived while user holds an unapplied draft.
        _updateEntryDirtyAndValidation(entry, true);
        if (entry->_writeState == static_cast<int>(WriteState::Loaded) ||
            entry->_writeState == static_cast<int>(WriteState::ModifiedLocally)) {
            entry->_statusMessage = tr("Vehicle reported confirmed value %1 while local draft remains %2.")
                                        .arg(confirmedValue)
                                        .arg(entry->_draftText);
        }
    }

    emit entry->entryChanged();
    _refreshDirtyCount();
    _refreshFlashAndRebootState();
    _refreshReadSummary();
}

void VEGAParameterController::_refreshReadSummary()
{
    _missingParameterNames.clear();
    _loadedCount = 0;
    for (const VEGAParameterEntry* entry : _entries) {
        if (entry->_presentOnVehicle) {
            ++_loadedCount;
        } else {
            _missingParameterNames.append(entry->_name);
        }
    }

    ParameterManager* const paramMgr = _vehicle ? _vehicle->parameterManager() : nullptr;
    if (!_isLinkConnected()) {
        if ((_readState == ReadState::Loading) || (_loadedCount == 0)) {
            _readState = ReadState::Disconnected;
            _readStatusMessage = tr("Vehicle link disconnected.");
        }
    } else if (!paramMgr) {
        _readState = ReadState::NotLoaded;
        _readStatusMessage = tr("Parameter manager unavailable.");
    } else if (paramMgr->parametersReady() && !_refreshCycleActive) {
        if (paramMgr->missingParameters() || !_missingParameterNames.isEmpty()) {
            _readState = ReadState::PartialMissing;
            _readStatusMessage = tr("Loaded %1 of %2 parameters; %3 missing from vehicle response.")
                                     .arg(_loadedCount)
                                     .arg(_entries.size())
                                     .arg(_missingParameterNames.size());
        } else {
            _readState = ReadState::Loaded;
            _readProgress = 1.0;
            _readStatusMessage =
                _calVolatile
                    ? tr("All %1 parameters loaded (RAM-only / storage fallback).").arg(_loadedCount)
                    : tr("All %1 parameters loaded (A/B U5 flash active, seq %2).").arg(_loadedCount).arg(_storSeq);
        }
    } else if (_readState != ReadState::FailedTimeout) {
        if (paramMgr->loadProgress() > 0.0f || _loadedCount > 0) {
            _readState = ReadState::Loading;
            _readStatusMessage =
                tr("Loading parameters from VEGA ARIES (%1/%2)...").arg(_loadedCount).arg(_entries.size());
        } else {
            _readState = (_loadedCount == 0) ? ReadState::Loading : _readState;
            if (_readStatusMessage.isEmpty()) {
                _readStatusMessage = tr("Waiting for parameter list from VEGA ARIES...");
            }
        }
    }

    emit stateChanged();
}

void VEGAParameterController::_setBanner(const QString& message, BannerSeverity severity)
{
    _lastBannerMessage = message;
    _lastBannerSeverity = static_cast<int>(severity);
    emit bannerChanged();
}

bool VEGAParameterController::_validateDraft(const VEGAParameterEntry* entry, const QString& text, qint32& outValue,
                                             QString& outError) const
{
    if (!entry) {
        outError = tr("No parameter selected.");
        return false;
    }

    if (entry->_readOnly) {
        outError = tr("%1 is read-only and cannot be modified.").arg(entry->_name);
        return false;
    }

    const QString trimmed = text.trimmed();
    static const QRegularExpression intPattern(QStringLiteral("^[-+]?[0-9]+$"));
    if (!intPattern.match(trimmed).hasMatch()) {
        outError = tr("Enter a valid signed integer value for %1.").arg(entry->_name);
        return false;
    }

    bool ok = false;
    const qlonglong parsed = trimmed.toLongLong(&ok, 10);
    if (!ok || (parsed < std::numeric_limits<qint32>::min()) || (parsed > std::numeric_limits<qint32>::max())) {
        outError = tr("Value for %1 exceeds 32-bit signed integer limits.").arg(entry->_name);
        return false;
    }

    const qint32 candidate = static_cast<qint32>(parsed);
    if (!_validateCandidateMap(entry, candidate, nullptr, outError)) {
        return false;
    }

    outValue = candidate;
    return true;
}

bool VEGAParameterController::_validateCandidateMap(const VEGAParameterEntry* entry, qint32 candidate,
                                                    const QHash<QString, qint32>* overrides, QString& outError) const
{
    if (!entry) {
        outError = tr("No parameter selected.");
        return false;
    }

    if (entry->_name == QLatin1String("FRAME_CLASS")) {
        if (candidate != 1) {
            outError = tr("FRAME_CLASS must be 1 (Quad). No other frame class is supported by firmware.");
            return false;
        }
    } else if (entry->_name == QLatin1String("FRAME_TYPE")) {
        if ((candidate != 0) && (candidate != 1)) {
            outError = tr("FRAME_TYPE must be 0 (Plus) or 1 (X).");
            return false;
        }
    } else if (entry->_name == QLatin1String("BRD_ROT")) {
        static constexpr std::array<qint32, 12> kAllowedRotations = {0, 2, 4, 6, 8, 10, 12, 14, 16, 20, 24, 25};
        if (std::find(kAllowedRotations.cbegin(), kAllowedRotations.cend(), candidate) == kAllowedRotations.cend()) {
            outError = tr("BRD_ROT (%1) must be one of the 12 firmware-supported orthogonal rotations.").arg(candidate);
            return false;
        }
    }

    if ((candidate < entry->_minValue) || (candidate > entry->_maxValue)) {
        outError = tr("Value %1 for %2 is out of range [%3, %4].")
                       .arg(candidate)
                       .arg(entry->_name)
                       .arg(entry->_minValue)
                       .arg(entry->_maxValue);
        return false;
    }

    auto peerValue = [&](const QString& peerName, qint32& outPeerVal) -> bool {
        if (overrides && overrides->contains(peerName)) {
            outPeerVal = overrides->value(peerName);
            return true;
        }
        const VEGAParameterEntry* const peer = _entriesByName.value(peerName, nullptr);
        if (peer && peer->_presentOnVehicle) {
            outPeerVal = peer->_confirmedValue;
            return true;
        }
        return false;
    };

    if (entry->_name == QLatin1String("BARO_MIN_PA")) {
        qint32 maxVal = 0;
        if (peerValue(QStringLiteral("BARO_MAX_PA"), maxVal) && (candidate >= maxVal)) {
            outError =
                tr("BARO_MIN_PA (%1) must be strictly less than active BARO_MAX_PA (%2).").arg(candidate).arg(maxVal);
            return false;
        }
    } else if (entry->_name == QLatin1String("BARO_MAX_PA")) {
        qint32 minVal = 0;
        if (peerValue(QStringLiteral("BARO_MIN_PA"), minVal) && (minVal >= candidate)) {
            outError = tr("BARO_MAX_PA (%1) must be strictly greater than active BARO_MIN_PA (%2).")
                           .arg(candidate)
                           .arg(minVal);
            return false;
        }
    }

    struct CrossBoundRule
    {
        const char* lower;
        const char* upper;
        bool strict;
    };

    static constexpr std::array<CrossBoundRule, 13> kBatteryCrossRules = {{
        {"BATT_CRIT_LO_MV", "BATT_WARN_LO_MV", true},
        {"BATT_WARN_LO_MV", "BATT_WARN_HI_MV", true},
        {"BATT_WARN_HI_MV", "BATT_CRIT_HI_MV", true},
        {"BATT_CRIT_HI_MV", "BATT_ADC_FS_MV", false},
        {"ATT_ACC_MIN_MG", "ATT_ACC_MAX_MG", true},
        {"RC1_MIN", "RC1_TRIM", true},
        {"RC1_TRIM", "RC1_MAX", true},
        {"RC2_MIN", "RC2_TRIM", true},
        {"RC2_TRIM", "RC2_MAX", true},
        {"RC3_MIN", "RC3_TRIM", true},
        {"RC3_TRIM", "RC3_MAX", true},
        {"RC4_MIN", "RC4_TRIM", true},
        {"RC4_TRIM", "RC4_MAX", true},
    }};
    for (const CrossBoundRule& rule : kBatteryCrossRules) {
        const bool isLower = (entry->_name == QLatin1String(rule.lower));
        const bool isUpper = (entry->_name == QLatin1String(rule.upper));
        if (!isLower && !isUpper) {
            continue;
        }
        const QString peerName = QString::fromLatin1(isLower ? rule.upper : rule.lower);
        qint32 peerVal = 0;
        if (!peerValue(peerName, peerVal)) {
            continue;
        }
        const qint32 lo = isLower ? candidate : peerVal;
        const qint32 hi = isLower ? peerVal : candidate;
        if ((lo > hi) || (rule.strict && (lo == hi))) {
            outError =
                tr("Required order: %1 %2 %3 (currently %4 vs %5).")
                    .arg(QString::fromLatin1(rule.lower), rule.strict ? QStringLiteral("<") : QStringLiteral("<="),
                         QString::fromLatin1(rule.upper))
                    .arg(lo)
                    .arg(hi);
            return false;
        }
    }

    for (int ch = 1; ch <= 4; ++ch) {
        const QString minName = QStringLiteral("RC%1_MIN").arg(ch);
        const QString maxName = QStringLiteral("RC%1_MAX").arg(ch);
        if ((entry->_name == minName) || (entry->_name == maxName)) {
            qint32 peerVal = 0;
            const QString peerName = (entry->_name == minName) ? maxName : minName;
            if (peerValue(peerName, peerVal)) {
                const qint32 lo = (entry->_name == minName) ? candidate : peerVal;
                const qint32 hi = (entry->_name == minName) ? peerVal : candidate;
                if ((hi - lo) < 400) {
                    outError = tr("RC%1 span (%2 us) must be at least 400 us.").arg(ch).arg(hi - lo);
                    return false;
                }
            }
        }
    }

    static constexpr std::array<const char*, 4> kPrimaryRcAxisParams = {{
        "RC_MAP_ROLL",
        "RC_MAP_PITCH",
        "RC_MAP_THROTTLE",
        "RC_MAP_YAW",
    }};
    const bool isPrimaryRcAxis =
        std::any_of(kPrimaryRcAxisParams.cbegin(), kPrimaryRcAxisParams.cend(),
                    [&](const char* paramName) { return entry->_name == QLatin1String(paramName); });
    if (isPrimaryRcAxis && (candidate > 0)) {
        for (const char* peerParamName : kPrimaryRcAxisParams) {
            const QString peerName = QString::fromLatin1(peerParamName);
            if (peerName == entry->_name) {
                continue;
            }
            qint32 peerVal = 0;
            if (peerValue(peerName, peerVal) && (peerVal == candidate)) {
                outError = tr("Channel %1 is already assigned to %2.").arg(candidate).arg(peerName);
                return false;
            }
        }
    }

    float encoded = 0.0f;
    qint32 decoded = 0;
    if (!VEGAFirmwarePlugin::encodeVegaInt32AsFloat(candidate, encoded) ||
        !VEGAFirmwarePlugin::decodeVegaFloatEncodedInt32(encoded, decoded) || (decoded != candidate)) {
        outError = tr("Value %1 cannot be represented exactly over VEGA float32 wire encoding.").arg(candidate);
        return false;
    }

    return true;
}

bool VEGAParameterController::_isLinkConnected() const
{
    if (!_vehicle) {
        return false;
    }

    VehicleLinkManager* const linkMgr = _vehicle->vehicleLinkManager();
    return linkMgr && !linkMgr->primaryLink().expired() && !linkMgr->communicationLost();
}

int VEGAParameterController::_defaultComponentId() const
{
    return _vehicle ? _vehicle->defaultComponentId() : static_cast<int>(MAV_COMP_ID_AUTOPILOT1);
}

void VEGAParameterController::_restoreFactToConfirmed(const QString& name, qint32 confirmedValue)
{
    ParameterManager* const paramMgr = _vehicle ? _vehicle->parameterManager() : nullptr;
    if (!paramMgr || !paramMgr->parameterExists(ParameterManager::defaultComponentId, name)) {
        return;
    }

    if (Fact* const fact = paramMgr->getParameter(ParameterManager::defaultComponentId, name)) {
        _suppressFactVehicleUpdate = true;
        fact->containerSetRawValue(QVariant::fromValue(confirmedValue));
        _suppressFactVehicleUpdate = false;
    }
}

void VEGAParameterController::_updateEntryDirtyAndValidation(VEGAParameterEntry* entry, bool clearTransientState)
{
    if (!entry) {
        return;
    }

    if (entry->_readOnly) {
        entry->_dirty = false;
        entry->_draftValid = true;
        _refreshDirtyCount();
        return;
    }

    const QString trimmed = entry->_draftText.trimmed();
    bool ok = false;
    const qlonglong parsed = trimmed.toLongLong(&ok, 10);
    entry->_dirty = entry->_presentOnVehicle && (!ok || (parsed != static_cast<qlonglong>(entry->_confirmedValue)));

    qint32 validated = 0;
    QString error;
    entry->_draftValid = _validateDraft(entry, entry->_draftText, validated, error);
    if (!entry->_draftValid) {
        entry->_statusMessage = error;
    } else if (clearTransientState && entry->_dirty) {
        entry->_statusMessage.clear();
    }

    if (clearTransientState && (_pendingParamName != entry->_name)) {
        entry->_writeState =
            entry->_dirty ? static_cast<int>(WriteState::ModifiedLocally) : static_cast<int>(WriteState::Loaded);
    }
    _refreshDirtyCount();
}

void VEGAParameterController::_refreshDirtyCount()
{
    int nextDirty = 0;
    for (const VEGAParameterEntry* entry : _entries) {
        if (entry && entry->_dirty) {
            ++nextDirty;
        }
    }
    if (_dirtyCount != nextDirty) {
        _dirtyCount = nextDirty;
        emit dirtyCountChanged();
    }
}

void VEGAParameterController::_commitFlashBaselineToConfirmed()
{
    for (VEGAParameterEntry* const entry : _entries) {
        if (entry && entry->_presentOnVehicle) {
            const bool wasFlashDirty = entry->flashDirty();
            entry->_flashValue = entry->_confirmedValue;
            entry->_flashBaselineInit = true;
            if (wasFlashDirty) {
                emit entry->entryChanged();
            }
        }
    }
}

void VEGAParameterController::_refreshFlashAndRebootState()
{
    const VEGAParameterEntry* const calVolEntry = _entriesByName.value(QStringLiteral("CAL_VOLATILE"), nullptr);
    const bool nextCalVolatile =
        (calVolEntry && calVolEntry->_presentOnVehicle) ? (calVolEntry->_confirmedValue != 0) : true;

    const VEGAParameterEntry* const storSeqEntry = _entriesByName.value(QStringLiteral("STOR_SEQ"), nullptr);
    const int nextStorSeq = (storSeqEntry && storSeqEntry->_presentOnVehicle) ? storSeqEntry->_confirmedValue : 0;

    int nextFlashDirty = 0;
    int nextRebootReq = 0;
    const bool calChanged = (_calVolatile != nextCalVolatile);
    for (VEGAParameterEntry* const entry : _entries) {
        if (!entry) {
            continue;
        }
        if (calChanged && (entry->_volatileStorage != nextCalVolatile)) {
            entry->_volatileStorage = nextCalVolatile;
            emit entry->entryChanged();
        }
        if (entry->flashDirty()) {
            ++nextFlashDirty;
        }
        if (entry->rebootPending()) {
            ++nextRebootReq;
        }
    }

    const bool changed = calChanged || (_storSeq != nextStorSeq) || (_flashDirtyCount != nextFlashDirty) ||
                         (_rebootRequiredCount != nextRebootReq);
    _calVolatile = nextCalVolatile;
    _storSeq = nextStorSeq;
    _flashDirtyCount = nextFlashDirty;
    _rebootRequiredCount = nextRebootReq;
    if (changed) {
        emit flashStateChanged();
    }
}
