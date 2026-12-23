// SPDX-License-Identifier: BSD-3-Clause
// accessiblecache_p.h: a view of Qt's iOS plugin is asked to forget its accessibility
// elements through a method that is not Qt API. Here: that the method is called where a view
// has it, and that nothing is called where it has none or one of another shape. The file is
// compiled into this test; on a device: tests/manual/dialogs.md.
#include "accessiblecache_p.h"

#include <QTest>

#import <Foundation/Foundation.h>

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

using namespace NativeExtras;

class AccessibleCacheTest : public QObject
{
    Q_OBJECT

private slots:
    void clearsWhereTheViewCan();
    void nothingWhereTheViewCannot();
    void nothingWhereTheMethodHasAnotherShape();
    void nothingWithoutAView();
};

void AccessibleCacheTest::clearsWhereTheViewCan()
{
    TestViewWithCache *view = [[TestViewWithCache alloc] init];
    QVERIFY(clearAccessibleCache((__bridge void *)view));
    QCOMPARE(view.cleared, 1);
    QVERIFY(clearAccessibleCache((__bridge void *)view));
    QCOMPARE(view.cleared, 2);
}

void AccessibleCacheTest::nothingWhereTheViewCannot()
{
    TestViewWithoutCache *view = [[TestViewWithoutCache alloc] init];
    QVERIFY(!clearAccessibleCache((__bridge void *)view));
}

void AccessibleCacheTest::nothingWhereTheMethodHasAnotherShape()
{
    TestViewWithAnotherCache *view = [[TestViewWithAnotherCache alloc] init];
    QVERIFY(!clearAccessibleCache((__bridge void *)view));
    QCOMPARE(view.called, 0);
}

void AccessibleCacheTest::nothingWithoutAView()
{
    QVERIFY(!clearAccessibleCache(nullptr));
}

QTEST_APPLESS_MAIN(AccessibleCacheTest)
#include "accessiblecachetest.moc"
