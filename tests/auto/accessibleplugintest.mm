// SPDX-License-Identifier: BSD-3-Clause
// accessibleplugin_p.h: what the modules lean on in the accessibility code of Qt's iOS
// plugin, none of it Qt API. Here the guards: that a view's method is called where the view
// has it, and nothing where it has none or one of another shape; and that the scroll method
// of the element class is given for replacing only where the class itself has it, in
// UIKit's shape, beside its id. The file is compiled into this test; on a device:
// tests/manual/dialogs.md and tests/manual/shell.md.
#include "accessibleplugin_p.h"

#include <QTest>

#import <Foundation/Foundation.h>
#import <objc/runtime.h>

// as Qt's view has it (quiview_accessibility.mm)
@interface TestViewWithCache : NSObject
@property (nonatomic) int cleared;
- (void)clearAccessibleCache;
@end

@implementation TestViewWithCache
- (void)clearAccessibleCache
{
    ++_cleared;
}
@end

// as a view of a Qt whose plugin has no such method
@interface TestViewWithoutCache : NSObject
@end

@implementation TestViewWithoutCache
@end

// as a view of a Qt that kept the name and gave the method a result
@interface TestViewWithAnotherCache : NSObject
@property (nonatomic) int called;
- (BOOL)clearAccessibleCache;
@end

@implementation TestViewWithAnotherCache
- (BOOL)clearAccessibleCache
{
    ++_called;
    return YES;
}
@end

// as Qt's element has them (quiaccessibilityelement.mm): the id and UIKit's scroll method
@interface TestElement : NSObject
@property (nonatomic, readonly) unsigned axid;
- (BOOL)accessibilityScroll:(NSInteger)direction;
@end

@implementation TestElement
- (unsigned)axid
{
    return 7;
}
- (BOOL)accessibilityScroll:(NSInteger)direction
{
    return direction == 4;
}
@end

// as the element of a Qt that left the scroll to a class above: the method is there, but
// it is the other class's, and every object of that class would get the replacement
@interface TestElementThatInherits : TestElement
@end

@implementation TestElementThatInherits
- (unsigned)axid
{
    return 8;
}
@end

// as the element of a Qt whose id lives in a class above
@interface TestElementWithInheritedId : TestElement
@end

@implementation TestElementWithInheritedId
- (BOOL)accessibilityScroll:(NSInteger)direction
{
    return direction == 3;
}
@end

// the name kept, the direction another type
@interface TestElementWithAnotherDirection : NSObject
@property (nonatomic, readonly) unsigned axid;
- (BOOL)accessibilityScroll:(NSString *)direction;
@end

@implementation TestElementWithAnotherDirection
- (unsigned)axid
{
    return 9;
}
- (BOOL)accessibilityScroll:(NSString *)direction
{
    return direction.length > 0;
}
@end

// the name kept, no answer
@interface TestElementWithoutAnswer : NSObject
@property (nonatomic, readonly) unsigned axid;
- (void)accessibilityScroll:(NSInteger)direction;
@end

@implementation TestElementWithoutAnswer
- (unsigned)axid
{
    return 10;
}
- (void)accessibilityScroll:(NSInteger)direction
{
    (void)direction;
}
@end

// the id an object
@interface TestElementWithAnotherId : NSObject
@property (nonatomic, readonly) NSString *axid;
- (BOOL)accessibilityScroll:(NSInteger)direction;
@end

@implementation TestElementWithAnotherId
- (NSString *)axid
{
    return @"11";
}
- (BOOL)accessibilityScroll:(NSInteger)direction
{
    return direction == 4;
}
@end

using namespace NativeExtras;

class AccessiblePluginTest : public QObject
{
    Q_OBJECT

private slots:
    void clearsWhereTheViewCan();
    void nothingWhereTheViewCannot();
    void nothingWhereTheMethodHasAnotherShape();
    void nothingWithoutAView();
    void theScrollMethodOfAClassThatHasItItself();
    void noScrollMethodWhereItIsInherited();
    void noScrollMethodWhereTheIdIsInherited();
    void noScrollMethodOfAnotherShape();
    void noScrollMethodWithoutAClass();
    void anIdOnlyWhereTheObjectHasOne();
};

void AccessiblePluginTest::clearsWhereTheViewCan()
{
    TestViewWithCache *view = [[TestViewWithCache alloc] init];
    QVERIFY(clearAccessibleCache((__bridge void *)view));
    QCOMPARE(view.cleared, 1);
    QVERIFY(clearAccessibleCache((__bridge void *)view));
    QCOMPARE(view.cleared, 2);
}

void AccessiblePluginTest::nothingWhereTheViewCannot()
{
    TestViewWithoutCache *view = [[TestViewWithoutCache alloc] init];
    QVERIFY(!clearAccessibleCache((__bridge void *)view));
}

void AccessiblePluginTest::nothingWhereTheMethodHasAnotherShape()
{
    TestViewWithAnotherCache *view = [[TestViewWithAnotherCache alloc] init];
    QVERIFY(!clearAccessibleCache((__bridge void *)view));
    QCOMPARE(view.called, 0);
}

void AccessiblePluginTest::nothingWithoutAView()
{
    QVERIFY(!clearAccessibleCache(nullptr));
}

void AccessiblePluginTest::theScrollMethodOfAClassThatHasItItself()
{
    void *method = scrollMethodToReplace((__bridge void *)TestElement.class);
    QVERIFY(method);
    QCOMPARE(method,
             static_cast<void *>(class_getInstanceMethod(
                     TestElement.class, NSSelectorFromString(@"accessibilityScroll:"))));
}

void AccessiblePluginTest::noScrollMethodWhereItIsInherited()
{
    // the runtime finds the method, the one of the class above
    QVERIFY(class_getInstanceMethod(TestElementThatInherits.class,
                                    NSSelectorFromString(@"accessibilityScroll:")));
    QVERIFY(!scrollMethodToReplace((__bridge void *)TestElementThatInherits.class));
}

void AccessiblePluginTest::noScrollMethodWhereTheIdIsInherited()
{
    QVERIFY(!scrollMethodToReplace((__bridge void *)TestElementWithInheritedId.class));
}

void AccessiblePluginTest::noScrollMethodOfAnotherShape()
{
    QVERIFY(!scrollMethodToReplace((__bridge void *)TestElementWithAnotherDirection.class));
    QVERIFY(!scrollMethodToReplace((__bridge void *)TestElementWithoutAnswer.class));
    QVERIFY(!scrollMethodToReplace((__bridge void *)TestElementWithAnotherId.class));
    QVERIFY(!scrollMethodToReplace((__bridge void *)TestViewWithCache.class));
}

void AccessiblePluginTest::noScrollMethodWithoutAClass()
{
    QVERIFY(!scrollMethodToReplace(nullptr));
}

void AccessiblePluginTest::anIdOnlyWhereTheObjectHasOne()
{
    QVERIFY(hasAccessibleId((__bridge void *)[[TestElement alloc] init]));
    QVERIFY(!hasAccessibleId((__bridge void *)[[TestViewWithCache alloc] init]));
    QVERIFY(!hasAccessibleId(nullptr));
}

QTEST_APPLESS_MAIN(AccessiblePluginTest)
#include "accessibleplugintest.moc"
