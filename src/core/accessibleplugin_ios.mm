// SPDX-License-Identifier: BSD-3-Clause
// accessibleplugin_p.h says what this is for. Compiled with ARC (see CMakeLists.txt). Only
// Foundation and the runtime: tests/auto compiles this file into a test that runs on a Mac.
#include "accessibleplugin_p.h"

#import <Foundation/Foundation.h>
#import <objc/runtime.h>

#include <cstdlib>
#include <cstring>

namespace NativeExtras {

namespace {

// the method of that name that `cls` implements itself; class_getInstanceMethod() would
// also give one of a class above
Method ownMethod(Class cls, SEL name)
{
    unsigned int count = 0;
    Method *methods = class_copyMethodList(cls, &count);
    Method found = nullptr;
    for (unsigned int i = 0; i < count && !found; ++i) {
        if (sel_isEqual(method_getName(methods[i]), name))
            found = methods[i];
    }
    std::free(methods);
    return found;
}

bool returns(Method method, const char *type)
{
    char returned[16] = {};
    method_getReturnType(method, returned, sizeof(returned));
    return std::strcmp(returned, type) == 0;
}

bool takes(Method method, unsigned int index, const char *type)
{
    char taken[16] = {};
    method_getArgumentType(method, index, taken, sizeof(taken));
    return std::strcmp(taken, type) == 0;
}

} // namespace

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

void *scrollMethodToReplace(void *elementClass)
{
    Class cls = (__bridge Class)elementClass;
    if (!cls)
        return nullptr;
    // the shapes Qt 6.11 has: QAccessible::Id, an unsigned, without arguments; and UIKit's
    // method, whose direction is an NSInteger
    Method getter = ownMethod(cls, NSSelectorFromString(@"axid"));
    Method scroll = ownMethod(cls, NSSelectorFromString(@"accessibilityScroll:"));
    if (!getter || method_getNumberOfArguments(getter) != 2 || !returns(getter, @encode(unsigned)))
        return nullptr;
    if (!scroll || method_getNumberOfArguments(scroll) != 3 || !returns(scroll, @encode(BOOL))
        || !takes(scroll, 2, @encode(NSInteger))) {
        return nullptr;
    }
    return scroll;
}

bool hasAccessibleId(void *element)
{
    NSObject *object = (__bridge NSObject *)element;
    return object && [object respondsToSelector:NSSelectorFromString(@"axid")];
}

} // namespace NativeExtras
