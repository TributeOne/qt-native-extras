// SPDX-License-Identifier: BSD-3-Clause
// Platforms whose accessibility bridge keeps no list of elements per window that Qt would
// not renew by itself.
#include "accessiblerows_p.h"

namespace NativeExtras::AccessibleRows {

void forgetElements(QQuickWindow *) {}

} // namespace NativeExtras::AccessibleRows
