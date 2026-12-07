//
//  SCValdiPoolTransformDiagnostics.h
//  valdi-ios
//

#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

/**
 Diagnostics for transforms that survive view pool reuse.

 A recycled view should reach its new owner with an identity transform and no transform animation.
 These helpers record where a pooled view came from, check it when it is handed to a new owner, and
 log (rate limited) when it is not clean, so the owning surfaces show up in client logs.
 */

/// Records the component a view is leaving as it enters the view pool.
FOUNDATION_EXTERN void SCValdiPoolDiagnosticsWillEnqueue(UIView* view, NSString* _Nullable fromComponentPath);

/// Checks a view handed to a new owner. Only views previously passed to
/// SCValdiPoolDiagnosticsWillEnqueue are checked: immediately, and again once animations have had
/// time to start.
FOUNDATION_EXTERN void SCValdiPoolDiagnosticsDidMoveToOwner(UIView* view, NSString* _Nullable toComponentPath);

/// Number of times the view has entered the view pool. An animation queued for a view whose count
/// has changed since was meant for the view's previous owner.
FOUNDATION_EXTERN NSUInteger SCValdiPoolDiagnosticsReuseCount(UIView* _Nullable view);

/// Logs (rate limited) an animation that was queued for a view's previous owner and is being
/// flushed after the view was recycled. `skipped` says whether it was dropped instead of added.
FOUNDATION_EXTERN void SCValdiPoolDiagnosticsLogStaleAnimation(UIView* view, CAAnimation* animation, BOOL skipped);

/// Describes a transform problem on a recycled view at hand-off, or nil if it is clean.
FOUNDATION_EXTERN NSString* _Nullable SCValdiPoolDiagnosticsDescribeAtHandOff(UIView* view);

/// Describes a transform that renders differently from the model value while no transform
/// animation is attached, or nil if there is none.
FOUNDATION_EXTERN NSString* _Nullable SCValdiPoolDiagnosticsDescribeUnownedMotion(UIView* view);

NS_ASSUME_NONNULL_END
