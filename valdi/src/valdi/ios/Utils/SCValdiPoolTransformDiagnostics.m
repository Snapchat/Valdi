//
//  SCValdiPoolTransformDiagnostics.m
//  valdi-ios
//

#import "valdi/ios/Utils/SCValdiPoolTransformDiagnostics.h"

#import "valdi_core/SCValdiLogger.h"
#import "valdi_core/UIView+ValdiObjects.h"

#import <objc/runtime.h>
#import <stdatomic.h>

static const void* kPooledFromKey = &kPooledFromKey;
static const void* kReuseCountKey = &kReuseCountKey;
// Late enough for CoreAnimation to have started an animation that was pending when the view was bound.
static const NSTimeInterval kSettleDelaySeconds = 0.5;
static const CGFloat kTolerancePoints = 1.0;
static const int kMaxLogsPerProcess = 20;
static atomic_int sLogCount = 0;

static BOOL SCValdiTransformHasNoTranslation(CATransform3D transform)
{
    return fabs(transform.m41) < kTolerancePoints && fabs(transform.m42) < kTolerancePoints;
}

static NSString* SCValdiDescribeTranslation(CATransform3D transform)
{
    return [NSString stringWithFormat:@"(%.1f, %.1f)", transform.m41, transform.m42];
}

static NSString* SCValdiDescribeTransformAnimation(CAAnimation* animation)
{
    CABasicAnimation* basic = [animation isKindOfClass:[CABasicAnimation class]] ? (CABasicAnimation*)animation : nil;
    if (!basic) {
        return NSStringFromClass([animation class]);
    }
    NSString* from = [basic.fromValue isKindOfClass:[NSValue class]] ?
                         SCValdiDescribeTranslation([basic.fromValue CATransform3DValue]) :
                         @"?";
    NSString* to =
        [basic.toValue isKindOfClass:[NSValue class]] ? SCValdiDescribeTranslation([basic.toValue CATransform3DValue]) : @"?";
    return [NSString stringWithFormat:@"%@->%@ over %.2fs", from, to, basic.duration];
}

NSString* _Nullable SCValdiPoolDiagnosticsDescribeAtHandOff(UIView* view)
{
    CALayer* layer = view.layer;
    CAAnimation* animation = [layer animationForKey:@"transform"];
    if (animation) {
        return [NSString stringWithFormat:@"arrived with a transform animation %@",
                                          SCValdiDescribeTransformAnimation(animation)];
    }
    if (!SCValdiTransformHasNoTranslation(layer.transform)) {
        return [NSString stringWithFormat:@"arrived with model translation %@", SCValdiDescribeTranslation(layer.transform)];
    }
    return nil;
}

NSString* _Nullable SCValdiPoolDiagnosticsDescribeUnownedMotion(UIView* view)
{
    CALayer* layer = view.layer;
    if ([layer animationForKey:@"transform"]) {
        return nil;
    }
    CALayer* presentation = layer.presentationLayer;
    if (!presentation) {
        return nil;
    }
    CATransform3D model = layer.transform;
    CATransform3D rendered = presentation.transform;
    if (fabs(model.m41 - rendered.m41) < kTolerancePoints && fabs(model.m42 - rendered.m42) < kTolerancePoints) {
        return nil;
    }
    return [NSString stringWithFormat:@"renders translation %@ but model is %@ with no transform animation",
                                      SCValdiDescribeTranslation(rendered),
                                      SCValdiDescribeTranslation(model)];
}

static void SCValdiPoolDiagnosticsLog(UIView* view, NSString* from, NSString* to, NSString* problem)
{
    if (atomic_fetch_add(&sLogCount, 1) >= kMaxLogsPerProcess) {
        return;
    }
    SCLogValdiError(@"[ValdiPoolTransform] %@ %@ (from %@ to %@, animationKeys=%@)",
                    NSStringFromClass([view class]),
                    problem,
                    from,
                    to,
                    view.layer.animationKeys ?: @[]);
}

NSUInteger SCValdiPoolDiagnosticsReuseCount(UIView* _Nullable view)
{
    if (!view) {
        return 0;
    }
    return [objc_getAssociatedObject(view, kReuseCountKey) unsignedIntegerValue];
}

void SCValdiPoolDiagnosticsLogStaleAnimation(UIView* view, CAAnimation* animation, BOOL skipped)
{
    if (atomic_fetch_add(&sLogCount, 1) >= kMaxLogsPerProcess) {
        return;
    }
    SCLogValdiError(@"[ValdiPoolTransform] %@ %@ an animation queued for its previous owner %@ (now owned by %@)",
                    NSStringFromClass([view class]),
                    skipped ? @"skipped" : @"applied",
                    SCValdiDescribeTransformAnimation(animation),
                    [(id)view.valdiContext respondsToSelector:@selector(componentPath)] ?
                        [(id)view.valdiContext componentPath] :
                        @"?");
}

void SCValdiPoolDiagnosticsWillEnqueue(UIView* view, NSString* _Nullable fromComponentPath)
{
    objc_setAssociatedObject(
        view, kReuseCountKey, @(SCValdiPoolDiagnosticsReuseCount(view) + 1), OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(view, kPooledFromKey, fromComponentPath ?: @"?", OBJC_ASSOCIATION_COPY_NONATOMIC);
}

void SCValdiPoolDiagnosticsDidMoveToOwner(UIView* view, NSString* _Nullable toComponentPath)
{
    NSString* from = objc_getAssociatedObject(view, kPooledFromKey);
    if (!from || atomic_load(&sLogCount) >= kMaxLogsPerProcess) {
        return;
    }
    objc_setAssociatedObject(view, kPooledFromKey, nil, OBJC_ASSOCIATION_COPY_NONATOMIC);
    NSString* to = toComponentPath ?: @"?";

    NSString* problem = SCValdiPoolDiagnosticsDescribeAtHandOff(view);
    if (problem) {
        SCValdiPoolDiagnosticsLog(view, from, to, problem);
        return;
    }

    __weak UIView* weakView = view;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(kSettleDelaySeconds * NSEC_PER_SEC)),
                   dispatch_get_main_queue(),
                   ^{
                       UIView* strongView = weakView;
                       if (!strongView || !strongView.window) {
                           return;
                       }
                       NSString* settledProblem = SCValdiPoolDiagnosticsDescribeUnownedMotion(strongView);
                       if (settledProblem) {
                           SCValdiPoolDiagnosticsLog(strongView, from, to, settledProblem);
                       }
                   });
}
