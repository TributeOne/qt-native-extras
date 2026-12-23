// SPDX-License-Identifier: BSD-3-Clause
// Platforms without a native sheet: Sheet.nativeAvailable is false, and only the Qt Quick
// backend shows a sheet.
#include "sheetbackend_p.h"

namespace NativeExtras {

bool platformSheetAvailable()
{
    return false;
}

void preparePlatformSheet() { }

std::unique_ptr<SheetBackend> createPlatformSheetBackend()
{
    return nullptr;
}

} // namespace NativeExtras
