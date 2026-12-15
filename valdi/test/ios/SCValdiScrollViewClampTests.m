#import <UIKit/UIKit.h>
#import <XCTest/XCTest.h>
#import <objc/runtime.h>

#import "valdi_core/SCValdiScrollView.h"
#import "valdi_core/UIView+ValdiBase.h"
#import "valdi_core/UIView+ValdiObjects.h"

@interface SCValdiScrollDidScrollSpy : NSObject <UIScrollViewDelegate>
@property (nonatomic, assign) NSInteger didScrollCount;
@end

@implementation SCValdiScrollDidScrollSpy
- (void)scrollViewDidScroll:(UIScrollView *)scrollView
{
    self.didScrollCount++;
}
@end

@interface SCValdiFakeViewNode : NSObject
@property (nonatomic, assign) NSInteger scrollEventCount;
@property (nonatomic, assign) CGPoint lastScrollOffset;
@property (nonatomic, assign) BOOL isLayoutDirectionHorizontal;
@property (nonatomic, assign) BOOL isUpdatingScrollSpecs;
@end

@implementation SCValdiFakeViewNode
- (void)notifyOnScrollWithContentOffset:(CGPoint)contentOffset
                   updatedContentOffset:(CGPoint *)updatedContentOffset
                               velocity:(CGPoint)velocity
{
    // Like ViewNode::onScroll, drop events raised while a specs update is in flight.
    if (self.isUpdatingScrollSpecs) {
        return;
    }
    self.scrollEventCount++;
    self.lastScrollOffset = contentOffset;
}
@end

// Moves the offset during setContentSize: without it being a clamp, like an anchor or inset adjustment.
static IMP gOriginalSetContentSize;
static void SCValdiShiftingSetContentSize(UIScrollView *self, SEL _cmd, CGSize size)
{
    ((void (*)(id, SEL, CGSize))gOriginalSetContentSize)(self, _cmd, size);
    [self setContentOffset:CGPointMake(self.contentOffset.x, self.contentOffset.y + 30) animated:NO];
}

// Applies a real contentInset change during setContentSize:, after UIKit has done its own clamping.
static BOOL gApplyInsetOnResize;
static UIEdgeInsets gInsetToApply;
static void SCValdiInsetSetContentSize(UIScrollView *self, SEL _cmd, CGSize size)
{
    ((void (*)(id, SEL, CGSize))gOriginalSetContentSize)(self, _cmd, size);
    if (gApplyInsetOnResize) {
        self.contentInset = gInsetToApply;
    }
}

static BOOL SCValdiAlwaysTracking(UIScrollView *self, SEL _cmd)
{
    return YES;
}

@interface SCValdiScrollViewClampTests : XCTestCase
@end

@implementation SCValdiScrollViewClampTests {
    SCValdiScrollView *_scrollView;
    SCValdiScrollDidScrollSpy *_spy;
}

- (void)setUp
{
    _scrollView = [[SCValdiScrollView alloc] initWithFrame:CGRectMake(0, 0, 320, 480)];
    [_scrollView layoutIfNeeded];
    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointZero contentSize:CGSizeMake(320, 2000) animated:NO];
    // Overscroll the way a top bounce does.
    [_scrollView.innerScrollView setContentOffset:CGPointMake(0, -100) animated:NO];
    _spy = [[SCValdiScrollDidScrollSpy alloc] init];
    _scrollView.innerScrollView.delegate = _spy;
}

- (void)drainMainQueue
{
    XCTestExpectation *drained = [self expectationWithDescription:@"main queue drained"];
    dispatch_async(dispatch_get_main_queue(), ^{
        [drained fulfill];
    });
    [self waitForExpectations:@[ drained ] timeout:2];
}

- (void)testClampedOffsetIsNotPushedBackAndDelegateIsToldOnce
{
    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, -100) contentSize:CGSizeMake(320, 400) animated:NO];
    XCTAssertEqualWithAccuracy(_scrollView.innerScrollView.contentOffset.y, 0, 0.01, @"UIKit's clamped offset must stand");

    NSInteger countBeforeDrain = _spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(_spy.didScrollCount - countBeforeDrain, 1, @"Valdi must hear the real offset exactly once");
}

- (void)testSecondUpdateBeforeNotificationDoesNotRestoreStaleOffset
{
    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, -100) contentSize:CGSizeMake(320, 400) animated:NO];
    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, -100) contentSize:CGSizeMake(320, 420) animated:NO];
    XCTAssertEqualWithAccuracy(_scrollView.innerScrollView.contentOffset.y, 0, 0.01);

    NSInteger countBeforeDrain = _spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(_spy.didScrollCount - countBeforeDrain, 1, @"Two updates in one turn must coalesce into one notification");
}

- (void)testDistinctOffsetFromValdiIsStillApplied
{
    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, -100) contentSize:CGSizeMake(320, 400) animated:NO];
    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, 50) contentSize:CGSizeMake(320, 2000) animated:NO];
    XCTAssertEqualWithAccuracy(_scrollView.innerScrollView.contentOffset.y, 50, 0.01);

    NSInteger countBeforeDrain = _spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(_spy.didScrollCount - countBeforeDrain, 0, @"An explicit Valdi offset cancels the pending replay");
}

- (void)testPoolRecycleCancelsPendingNotification
{
    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, -100) contentSize:CGSizeMake(320, 400) animated:NO];
    [_scrollView willEnqueueIntoValdiPool];
    _scrollView.innerScrollView.delegate = _spy;

    NSInteger countBeforeDrain = _spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(_spy.didScrollCount - countBeforeDrain, 0, @"A recycled view must not replay the old clamp");
}

- (void)testOffsetWithoutResizeIsPushedAsBefore
{
    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, 300) contentSize:CGSizeMake(320, 2000) animated:NO];
    XCTAssertEqualWithAccuracy(_scrollView.innerScrollView.contentOffset.y, 300, 0.01);
}

- (void)testNonClampOffsetMoveDuringResizeStillPushesValdiOffset
{
    UIScrollView *inner = _scrollView.innerScrollView;
    gOriginalSetContentSize = class_getMethodImplementation([inner class], @selector(setContentSize:));
    static Class shifting;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        shifting = objc_allocateClassPair([inner class], "SCValdiShiftingInnerScrollView", 0);
        class_addMethod(shifting, @selector(setContentSize:), (IMP)SCValdiShiftingSetContentSize, "v@:{CGSize=dd}");
        objc_registerClassPair(shifting);
    });
    object_setClass(inner, shifting);
    [inner setContentOffset:CGPointMake(0, 300) animated:NO];

    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, 300) contentSize:CGSizeMake(320, 1000) animated:NO];
    XCTAssertEqualWithAccuracy(inner.contentOffset.y, 300, 0.01, @"A move that is not a clamp must not suppress Valdi's offset");

    NSInteger countBeforeDrain = _spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(_spy.didScrollCount - countBeforeDrain, 0);
}

- (void)testBottomClampIsKeptAndDelegateIsToldOnce
{
    UIScrollView *inner = _scrollView.innerScrollView;
    [inner setContentOffset:CGPointMake(0, 1520) animated:NO];

    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, 1520) contentSize:CGSizeMake(320, 1500) animated:NO];
    XCTAssertEqualWithAccuracy(inner.contentOffset.y, 1020, 0.01);

    NSInteger countBeforeDrain = _spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(_spy.didScrollCount - countBeforeDrain, 1);
}

- (void)testHorizontalClampIsKeptAndDelegateIsToldOnce
{
    SCValdiScrollView *horizontal = [[SCValdiScrollView alloc] initWithFrame:CGRectMake(0, 0, 320, 480)];
    [horizontal setValue:@YES forKey:@"_horizontalScroll"];
    [horizontal.innerScrollView setValue:@YES forKey:@"horizontalScroll"];
    [horizontal scrollSpecsDidChangeWithContentOffset:CGPointZero contentSize:CGSizeMake(2000, 480) animated:NO];
    [horizontal.innerScrollView setContentOffset:CGPointMake(-100, 0) animated:NO];
    SCValdiScrollDidScrollSpy *spy = [[SCValdiScrollDidScrollSpy alloc] init];
    horizontal.innerScrollView.delegate = spy;

    [horizontal scrollSpecsDidChangeWithContentOffset:CGPointMake(-100, 0) contentSize:CGSizeMake(400, 480) animated:NO];
    XCTAssertEqualWithAccuracy(horizontal.innerScrollView.contentOffset.x, 0, 0.01);

    NSInteger countBeforeDrain = spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(spy.didScrollCount - countBeforeDrain, 1);
}

- (void)testReplayDeliversTheRealOffsetToTheViewNode
{
    SCValdiFakeViewNode *viewNode = [[SCValdiFakeViewNode alloc] init];
    [_scrollView didMoveToValdiContext:nil viewNode:(id)viewNode];
    _scrollView.innerScrollView.valdiViewNode = (id)viewNode;
    XCTAssertNotNil(_scrollView.innerScrollView.delegate);

    viewNode.isUpdatingScrollSpecs = YES;
    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, -100) contentSize:CGSizeMake(320, 400) animated:NO];
    viewNode.isUpdatingScrollSpecs = NO;
    XCTAssertEqual(viewNode.scrollEventCount, 0, @"UIKit's clamp event is dropped during the specs update");

    [self drainMainQueue];
    XCTAssertEqual(viewNode.scrollEventCount, 1);
    XCTAssertEqualWithAccuracy(viewNode.lastScrollOffset.y, 0, 0.01, @"Valdi must learn UIKit's clamped offset");
}

- (void)testAnimatedFlagDoesNotPreventTheClampBeingKept
{
    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, -100) contentSize:CGSizeMake(320, 400) animated:YES];
    XCTAssertEqualWithAccuracy(_scrollView.innerScrollView.contentOffset.y, 0, 0.01);

    [self drainMainQueue];
    XCTAssertEqualWithAccuracy(_scrollView.innerScrollView.contentOffset.y, 0, 0.01, @"No animation back to the stale offset");
}

- (void)testFingerDownKeepsTheOldBehaviorAndPushesValdiOffset
{
    UIScrollView *inner = _scrollView.innerScrollView;
    static Class tracking;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        tracking = objc_allocateClassPair([inner class], "SCValdiTrackingInnerScrollView", 0);
        class_addMethod(tracking, @selector(isTracking), (IMP)SCValdiAlwaysTracking, "B@:");
        objc_registerClassPair(tracking);
    });
    object_setClass(inner, tracking);
    XCTAssertTrue(inner.isTracking);

    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, -100) contentSize:CGSizeMake(320, 400) animated:NO];
    XCTAssertEqualWithAccuracy(inner.contentOffset.y, -100, 0.01, @"The pull must stay continuous under the finger");

    NSInteger countBeforeDrain = _spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(_spy.didScrollCount - countBeforeDrain, 0, @"Nothing to replay while the finger is down");
}

- (void)useInsetChangingInnerScrollView
{
    UIScrollView *inner = _scrollView.innerScrollView;
    gOriginalSetContentSize = class_getMethodImplementation([inner class], @selector(setContentSize:));
    static Class insetClass;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        insetClass = objc_allocateClassPair([inner class], "SCValdiInsetChangingInnerScrollView", 0);
        class_addMethod(insetClass, @selector(setContentSize:), (IMP)SCValdiInsetSetContentSize, "v@:{CGSize=dd}");
        objc_registerClassPair(insetClass);
    });
    object_setClass(inner, insetClass);
}

- (void)testClampIsDetectedAgainstTheContentInsetRange
{
    UIScrollView *inner = _scrollView.innerScrollView;
    inner.contentInset = UIEdgeInsetsMake(60, 0, 0, 0);
    [inner setContentOffset:CGPointMake(0, -150) animated:NO];

    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, -150) contentSize:CGSizeMake(320, 400) animated:NO];
    XCTAssertEqualWithAccuracy(inner.contentOffset.y, -60, 0.01, @"UIKit clamps to -inset.top and that clamp must stand");

    NSInteger countBeforeDrain = _spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(_spy.didScrollCount - countBeforeDrain, 1);
}

- (void)testInsetDropAtTheEndMovesTheOffsetAsAClampAndIsSkipped
{
    [self useInsetChangingInnerScrollView];
    UIScrollView *inner = _scrollView.innerScrollView;
    inner.contentInset = UIEdgeInsetsMake(0, 0, 100, 0);
    [inner setContentOffset:CGPointMake(0, 620) animated:NO];
    gInsetToApply = UIEdgeInsetsZero;
    gApplyInsetOnResize = YES;

    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, 620) contentSize:CGSizeMake(320, 1001) animated:NO];
    gApplyInsetOnResize = NO;
    XCTAssertEqualWithAccuracy(inner.contentOffset.y, 521, 0.01, @"UIKit moved the offset into the new range and that stands");

    NSInteger countBeforeDrain = _spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(_spy.didScrollCount - countBeforeDrain, 1);
}

- (void)testTopInsetChangeAtRestIsNeitherSkippedNorReplayed
{
    [self useInsetChangingInnerScrollView];
    UIScrollView *inner = _scrollView.innerScrollView;
    [inner setContentOffset:CGPointZero animated:NO];
    gInsetToApply = UIEdgeInsetsMake(60, 0, 0, 0);
    gApplyInsetOnResize = YES;

    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointZero contentSize:CGSizeMake(320, 1000) animated:NO];
    gApplyInsetOnResize = NO;
    XCTAssertEqualWithAccuracy(inner.contentOffset.y, 0, 0.01);
    XCTAssertEqualWithAccuracy(inner.contentInset.top, 60, 0.01, @"The inset change really happened");

    NSInteger countBeforeDrain = _spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(_spy.didScrollCount - countBeforeDrain, 0, @"Not a clamp, so nothing to replay");
}

- (void)testSameResizeWithoutInsetChangeStillTakesTheSkipPath
{
    [self useInsetChangingInnerScrollView];
    UIScrollView *inner = _scrollView.innerScrollView;
    gApplyInsetOnResize = NO;

    [_scrollView scrollSpecsDidChangeWithContentOffset:CGPointMake(0, -100) contentSize:CGSizeMake(320, 400) animated:NO];
    XCTAssertEqualWithAccuracy(inner.contentOffset.y, 0, 0.01);

    NSInteger countBeforeDrain = _spy.didScrollCount;
    [self drainMainQueue];
    XCTAssertEqual(_spy.didScrollCount - countBeforeDrain, 1);
}

- (void)testSafeAreaCannotReachTheAdjustedInset
{
    XCTAssertEqual(_scrollView.innerScrollView.contentInsetAdjustmentBehavior, UIScrollViewContentInsetAdjustmentNever,
                   @"With .never only contentInset feeds adjustedContentInset, which _offsetWasClamped:to: relies on");
}

@end
