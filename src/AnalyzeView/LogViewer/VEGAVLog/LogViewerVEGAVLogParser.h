#pragma once

#include <QtCore/QString>

#include "LogParseResultPrivate.h"

/// Parser for VEGA ARIES v3.0 VLOG v1 (64 B/rec) and VLOG v2 (128 B/rec) binary logs.
namespace VEGAVLogParser {
    /// Returns true if the first 4 bytes of the file match the "VLOG" magic header.
    [[nodiscard]] bool isVLogFile(const QString &filePath);

    /// Parse a VLOG v1/v2 file into a canonical LogParseResult.
    LogParseResult parseFile(const QString &filePath,
                             const ProgressCallback &progressCallback = nullptr,
                             const CancelToken &cancelToken = nullptr);
}
