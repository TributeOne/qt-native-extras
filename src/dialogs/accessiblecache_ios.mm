// SPDX-License-Identifier: BSD-3-Clause
// accessiblecache_p.h says what this is for. Compiled with ARC (see CMakeLists.txt). Only
// Foundation: tests/auto compiles this file into a test that runs on a Mac.
#include "accessiblecache_p.h"

#import <Foundation/Foundation.h>

#include <cstring>

namespace NativeExtras {

bool clearAccessibleCache(void *view)
{
    NSObject *object = (__bridge NSObject *)view;
    const SEL forget = NSSelectorFromString(@"clearAccessibleCache");
    if (!object || ![object respondsToSelector:forget])
        return false;
    // the shape Qt 6.11 has: self and the selector, nothing more, and no result
    NSMethodSignature *signature = [object methodSignatureForSelector:forget];
    if (!signature || signature.numberOfArguments != 2
        || std::strcmp(signature.methodReturnType, @encode(void)) != 0) {
        return false;
    }
    ((void (*)(id, SEL))[object methodForSelector:forget])(object, forget);
    return true;
}

} // namespace NativeExtras
