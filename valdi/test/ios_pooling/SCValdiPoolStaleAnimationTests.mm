//
//  SCValdiPoolStaleAnimationTests.mm
//  Valdi
//
//  The animator queues layer animations during a render pass and adds them once the pass ends. A view
//  recycled through the pool inside that pass is already owned by another element by then, so the
//  queued animation must not reach it when the skip is enabled.
//

#import <XCTest/XCTest.h>

#import "valdi/ios/Animations/SCValdiAnimator.h"
#import "valdi/ios/Utils/SCValdiPoolTransformDiagnostics.h"

@interface SCValdiRecordingLayer : CALayer
@property (nonatomic, strong) NSMutableArray<NSString*>* addedKeys;
@end

@implementation SCValdiRecordingLayer

- (void)addAnimation:(CAAnimation*)anim forKey:(NSString*)key
{
    if (!self.addedKeys) {
        self.addedKeys = [NSMutableArray array];
    }
    [self.addedKeys addObject:key ?: @""];
    [super addAnimation:anim forKey:key];
}

@end

@interface SCValdiRecordingView : UIView
@end

@implementation SCValdiRecordingView

+ (Class)layerClass
{
    return [SCValdiRecordingLayer class];
}

@end

@interface SCValdiPoolStaleAnimationTests : XCTestCase
@end

@implementation SCValdiPoolStaleAnimationTests {
    UIView* _parent;
}

- (void)setUp
{
    [super setUp];
    _parent = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 300, 40)];
}

- (SCValdiAnimator*)makeAnimatorSkippingStale:(BOOL)skip
{
    SCValdiAnimator* animator = [[SCValdiAnimator alloc] initWithCurve:UIViewAnimationCurveLinear
                                                         controlPoints:nil
                                                              duration:7
                                                 beginFromCurrentState:NO
                                                             crossfade:NO
                                                             stiffness:0
                                                               damping:0];
    [animator setSkipStaleAnimationsOnRecycledViews:skip];
    return animator;
}

- (void)queueMarqueeOn:(UIView*)view animator:(SCValdiAnimator*)animator
{
    [animator addAnimationOnLayer:view.layer
                       forKeyPath:@"transform"
                            value:[NSValue valueWithCATransform3D:CATransform3DMakeTranslation(-216, 0, 0)]];
}

/// Queues a marquee translation, recycles the view, gives it to a new owner, then flushes.
- (NSArray<NSString*>*)flushAfterRecyclingWithSkip:(BOOL)skip
{
    SCValdiRecordingView* view = [[SCValdiRecordingView alloc] initWithFrame:CGRectMake(0, 0, 100, 20)];
    [_parent addSubview:view];
    SCValdiAnimator* animator = [self makeAnimatorSkippingStale:skip];
    [self queueMarqueeOn:view animator:animator];

    [view removeFromSuperview];
    view.layer.transform = CATransform3DIdentity;
    SCValdiPoolDiagnosticsWillEnqueue(view, @"Marquee@marquee/src/Marquee");
    [_parent addSubview:view];

    // A dropped animation still completes, so JS awaiting the animation is not left hanging. Hostless
    // tests never render, so only the dropped case completes deterministically here.
    XCTestExpectation* completed = skip ? [self expectationWithDescription:@"animator completion"] : nil;
    [animator addCompletion:^{
        [completed fulfill];
    }];
    [animator flushAnimations:[NSNull null]];
    if (completed) {
        [self waitForExpectations:@[ completed ] timeout:2];
    }

    XCTAssertTrue(CATransform3DIsIdentity(view.layer.transform),
                  @"The new owner's model transform must not be touched by the flush");
    return ((SCValdiRecordingLayer*)view.layer).addedKeys ?: @[];
}

- (void)testStaleAnimationIsDroppedWhenSkipIsEnabled
{
    XCTAssertEqualObjects([self flushAfterRecyclingWithSkip:YES], @[]);
}

- (void)testStaleAnimationStillAppliesWhenSkipIsDisabled
{
    XCTAssertEqualObjects([self flushAfterRecyclingWithSkip:NO], @[ @"transform" ]);
}

- (void)testAnimationOnViewThatWasNotRecycledIsAdded
{
    SCValdiRecordingView* view = [[SCValdiRecordingView alloc] initWithFrame:CGRectMake(0, 0, 100, 20)];
    [_parent addSubview:view];
    SCValdiAnimator* animator = [self makeAnimatorSkippingStale:YES];
    [self queueMarqueeOn:view animator:animator];
    [animator flushAnimations:[NSNull null]];

    XCTAssertEqualObjects(((SCValdiRecordingLayer*)view.layer).addedKeys, @[ @"transform" ]);
}

- (void)testAnimationQueuedAfterRecyclingIsAdded
{
    SCValdiRecordingView* view = [[SCValdiRecordingView alloc] initWithFrame:CGRectMake(0, 0, 100, 20)];
    SCValdiPoolDiagnosticsWillEnqueue(view, @"Previous@module/src/Previous");
    [_parent addSubview:view];
    SCValdiAnimator* animator = [self makeAnimatorSkippingStale:YES];
    [self queueMarqueeOn:view animator:animator];
    [animator flushAnimations:[NSNull null]];

    XCTAssertEqualObjects(((SCValdiRecordingLayer*)view.layer).addedKeys, @[ @"transform" ],
                          @"An animation the new owner queued after the hand-off is its own");
}

@end
