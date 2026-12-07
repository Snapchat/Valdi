//
//  SCValdiPoolTransformDiagnosticsTests.mm
//  Valdi
//

#import <XCTest/XCTest.h>

#import "valdi/ios/Utils/SCValdiPoolTransformDiagnostics.h"

@interface SCValdiPoolTransformDiagnosticsTests : XCTestCase
@end

@implementation SCValdiPoolTransformDiagnosticsTests

- (void)testCleanViewIsNotReported
{
    UIView* view = [UIView new];
    XCTAssertNil(SCValdiPoolDiagnosticsDescribeAtHandOff(view));
    XCTAssertNil(SCValdiPoolDiagnosticsDescribeUnownedMotion(view));
}

- (void)testStaleModelTranslationIsReported
{
    UIView* view = [UIView new];
    view.layer.transform = CATransform3DMakeTranslation(-216, 0, 0);

    NSString* problem = SCValdiPoolDiagnosticsDescribeAtHandOff(view);
    XCTAssertNotNil(problem);
    XCTAssertTrue([problem containsString:@"-216.0"], @"%@", problem);
}

- (void)testScaleWithoutTranslationIsNotReported
{
    UIView* view = [UIView new];
    view.layer.transform = CATransform3DMakeScale(2, 2, 1);
    XCTAssertNil(SCValdiPoolDiagnosticsDescribeAtHandOff(view));
}

- (void)testAttachedTransformAnimationIsReported
{
    UIView* view = [UIView new];
    CABasicAnimation* animation = [CABasicAnimation animationWithKeyPath:@"transform"];
    animation.fromValue = [NSValue valueWithCATransform3D:CATransform3DIdentity];
    animation.toValue = [NSValue valueWithCATransform3D:CATransform3DMakeTranslation(-216, 0, 0)];
    animation.duration = 7.2;
    [view.layer addAnimation:animation forKey:@"transform"];

    NSString* problem = SCValdiPoolDiagnosticsDescribeAtHandOff(view);
    XCTAssertNotNil(problem);
    XCTAssertTrue([problem containsString:@"-216.0"], @"%@", problem);
    XCTAssertTrue([problem containsString:@"7.20s"], @"%@", problem);
    XCTAssertNil(SCValdiPoolDiagnosticsDescribeUnownedMotion(view),
                 @"Motion with a listed animation has an owner and is not reported as unowned");
}

- (void)testHandOffWithoutPoolEntryIsIgnored
{
    UIView* view = [UIView new];
    view.layer.transform = CATransform3DMakeTranslation(-216, 0, 0);
    // Not tagged by SCValdiPoolDiagnosticsWillEnqueue, so this must be a no-op.
    SCValdiPoolDiagnosticsDidMoveToOwner(view, @"Owner@module/src/Owner");
}

@end
