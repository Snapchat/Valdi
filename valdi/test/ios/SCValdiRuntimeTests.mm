//
//  SCValdiRuntimeTests.m
//  ios_tests
//
//  Created by Simon Corsin on 4/28/21.
//

#import <Foundation/Foundation.h>
#import <XCTest/XCTest.h>
#import <OCMock/OCMock.h>

#import "valdi/ios/SCValdiRuntimeManager.h"
#import "valdi/ios/Views/SCValdiLabel.h"
#import "valdi/ios/Views/SCValdiTextField.h"
#import "valdi/ios/Text/NSAttributedString+Valdi.h"
#import "valdi/ios/Text/SCValdiFont.h"
#import "valdi/ios/Text/SCValdiFontAttributes.h"
#import "valdi/ios/Text/SCValdiCustomUnderlineStyle.h"
#import "valdi/ios/Gestures/SCValdiGestureRecognizers.h"
#import "valdi/ios/Utils/SCValdiImageFilter.h"
#import "valdi/runtime/Debugger/DebuggerService.hpp"
#import "valdi/runtime/RuntimeManager.hpp"
#import "valdi/runtime/Utils/AsyncGroup.hpp"
#import "valdi_core/cpp/Threading/DispatchQueue.hpp"
#import "valdi_core/cpp/Threading/GCDDispatchQueue.hpp"
#import "valdi_core/SCValdiScrollView.h"
#import "valdi_core/SCValdiRootView.h"
#import "valdi_core/SCValdiSharedLogger.h"
#import "valdi_core/UIView+ValdiBase.h"

#import <SCCValdiTest/SCCValdiTest.h>
#import <SCCValdiTestTypes/SCCValdiTestTypes.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wgnu-zero-variadic-macro-arguments"
#pragma clang diagnostic ignored "-Wgnu-statement-expression"

@interface SCValdiRuntimeManager (TestExposure)
- (void)_willEnterForeground;
- (void)_didEnterBackground;
@end

@interface SCCValdiTestListenerImpl: NSObject<SCCValdiTestListener>

@property (copy, nonatomic) dispatch_block_t onRenderCallback;

@end

@implementation SCCValdiTestListenerImpl

- (void)onRender
{
    if (self.onRenderCallback) {
        self.onRenderCallback();
    }
}

@end

@interface SCValdiRuntimeTestsCapturingLogger: NSObject<SCValdiLogger>

- (void)reset;
- (NSArray<NSString *> *)capturedMessages;

@end

@implementation SCValdiRuntimeTestsCapturingLogger {
    NSMutableArray<NSString *> *_messages;
}

- (instancetype)init
{
    self = [super init];
    if (self) {
        _messages = [NSMutableArray array];
    }
    return self;
}

- (BOOL)isLogEnabledForLevel:(SCValdiLoggerLevel)level
{
    (void)level;
    return YES;
}

- (void)outputLog:(NSString *)log forLevel:(SCValdiLoggerLevel)level
{
    (void)level;
    @synchronized (self) {
        [_messages addObject:log];
    }
}

- (void)reset
{
    @synchronized (self) {
        [_messages removeAllObjects];
    }
}

- (NSArray<NSString *> *)capturedMessages
{
    @synchronized (self) {
        return [_messages copy];
    }
}

@end

@interface SCValdiTextField (SCValdiRuntimeTests)

- (void)valdi_setFontAttributes:(SCValdiFontAttributes *)fontAttributes;
- (void)valdi_setValue:(id)textValue;
- (BOOL)_updateAttributedTextIfNeeded;

@end

@interface SCValdiRuntimeTests: XCTestCase

@property (strong, nonatomic) SCValdiRuntimeManager *runtimeManager;

@end

@implementation SCValdiRuntimeTests

- (id<SCValdiRuntimeProtocol>)runtime
{
    return self.runtimeManager.mainRuntime;
}

- (void)getRuntimeUsingBatch:(BOOL)useMainThreadBatch withBlock:(void(^)(id<SCValdiRuntimeProtocol> runtime))block
{
    @autoreleasepool {
        id<SCValdiRuntimeProtocol> runtime = self.runtimeManager.mainRuntime;
        if (useMainThreadBatch) {
            [runtime executeMainThreadBatch:^{
                block(runtime);
            }];
        } else {
            block(runtime);
        }
    }
}

- (void)getRuntimeWithBlock:(void(^)(id<SCValdiRuntimeProtocol> runtime))block
{
    [self getRuntimeUsingBatch:YES withBlock:block];
}

- (void)setUp
{
    self.runtimeManager = [SCValdiRuntimeManager new];

    self.continueAfterFailure = NO;
}

- (void)tearDown
{
    self.runtimeManager = nil;
}

- (Valdi::RuntimeManager *)_cppRuntimeManagerForRuntimeManager:(SCValdiRuntimeManager *)runtimeManager
{
    (void)runtimeManager.mainRuntime;
    return static_cast<Valdi::RuntimeManager *>(runtimeManager.cppInstance);
}

- (void)testDirectRuntimeManagerPreservesDebuggerServiceDefault
{
    Valdi::RuntimeManager *runtimeManagerCpp = [self _cppRuntimeManagerForRuntimeManager:self.runtimeManager];

    XCTAssertNotEqual(nullptr, runtimeManagerCpp);
    XCTAssertEqual(Valdi::kDebuggerServiceEnabled, runtimeManagerCpp->debuggerServiceEnabled());
}

- (void)testDirectRuntimeManagerCanExplicitlyDisableDebuggerService
{
    SCValdiRuntimeManager *runtimeManager = [SCValdiRuntimeManager new];
    [runtimeManager updateConfiguration:^(SCValdiConfiguration *configuration) {
        configuration.enableDebuggerService = NO;
    }];

    Valdi::RuntimeManager *runtimeManagerCpp = [self _cppRuntimeManagerForRuntimeManager:runtimeManager];

    XCTAssertNotEqual(nullptr, runtimeManagerCpp);
    XCTAssertFalse(runtimeManagerCpp->debuggerServiceEnabled());
}

- (void)testDirectRuntimeManagerAcceptsExplicitDebuggerServicePort
{
    SCValdiRuntimeManager *runtimeManager = [SCValdiRuntimeManager new];
    [runtimeManager updateConfiguration:^(SCValdiConfiguration *configuration) {
        configuration.debuggerServicePort = 13702;
    }];

    Valdi::RuntimeManager *runtimeManagerCpp = [self _cppRuntimeManagerForRuntimeManager:runtimeManager];

    XCTAssertNotEqual(nullptr, runtimeManagerCpp);
    XCTAssertEqual(Valdi::kDebuggerServiceEnabled, runtimeManagerCpp->debuggerServiceEnabled());
    std::optional<uint32_t> configuredPort = runtimeManagerCpp->getDebuggerServicePort();
    if (Valdi::kDebuggerServiceEnabled) {
        XCTAssertTrue(configuredPort.has_value());
        XCTAssertEqual((uint32_t)13702, configuredPort.value_or(0));
    } else {
        XCTAssertFalse(configuredPort.has_value());
    }
}

- (void)testInvalidExplicitDebuggerServicePortWarningIsValueRedacted
{
    id<SCValdiLogger> previousLogger = SCValdiGetSharedLogger();
    SCValdiRuntimeTestsCapturingLogger *logger = [SCValdiRuntimeTestsCapturingLogger new];
    SCValdiSetSharedLogger(logger);

    @try {
        for (NSNumber *invalidPort in @[@(-1), @(65536)]) {
            [logger reset];
            @autoreleasepool {
                SCValdiRuntimeManager *runtimeManager = [SCValdiRuntimeManager new];
                [runtimeManager updateConfiguration:^(SCValdiConfiguration *configuration) {
                    configuration.debuggerServicePort = invalidPort.integerValue;
                }];
                (void)runtimeManager.mainRuntime;
            }

            NSString *warning = nil;
            for (NSString *message in [logger capturedMessages]) {
                if ([message containsString:@"Ignoring invalid Valdi debugger service port"]) {
                    warning = message;
                    break;
                }
            }
            XCTAssertNotNil(warning);
            XCTAssertTrue([warning containsString:@"<redacted>"]);
            XCTAssertFalse([warning containsString:invalidPort.stringValue]);
        }
    } @finally {
        SCValdiSetSharedLogger(previousLogger);
    }
}

- (void)testRelativeLineHeightScalesNaturalLineHeightViaMultiple
{
    UIFont *font = [UIFont systemFontOfSize:14];
    CGFloat multiple = 1.5;
    SCValdiFont *valdiFont = [[SCValdiFont alloc] initWithFont:font
                                                     textStyle:nil
                                                       maxSize:0
                                                   fontManager:nil];
    SCValdiFontAttributes *fontAttributes = [NSAttributedString fontAttributesWithFont:valdiFont
                                                                                 color:nil
                                                                             textAlign:nil
                                                                            lineHeight:@(multiple)
                                                                  lineHeightAbsolute:nil
                                                                        textDecoration:nil
                                                                         letterSpacing:nil
                                                                         numberOfLines:@1
                                                                          textOverflow:nil];

    NSDictionary<NSAttributedStringKey, id> *attributes = [fontAttributes resolveAttributesWithIsRightToLeft:NO
                                                                                              traitCollection:nil];
    NSParagraphStyle *paragraphStyle = attributes[NSParagraphStyleAttributeName];
    NSNumber *baselineOffset = attributes[NSBaselineOffsetAttributeName];
    NSAttributedString *attributedString = [[NSAttributedString alloc] initWithString:@"Detroit Pistons"
                                                                           attributes:attributes];
    CGRect boundingRect = [attributedString boundingRectWithSize:CGSizeMake(CGFLOAT_MAX, CGFLOAT_MAX)
                                                         options:NSStringDrawingUsesLineFragmentOrigin
                                                         context:nil];

    // A relative lineHeight is a multiple of the font's natural line height (matching the C++ layout
    // TextLayoutLineHeight::getLineMetrics, which scales the font's ascent/descent, and the pre-reland
    // behavior). It is applied as lineHeightMultiple, not an absolute minimum/maximumLineHeight;
    // resolving it against font.pointSize instead clamped the line box below the glyphs and clipped
    // captions (SEARCH-48847).
    XCTAssertEqualWithAccuracy(paragraphStyle.lineHeightMultiple, multiple, 0.001);
    XCTAssertEqualWithAccuracy(paragraphStyle.minimumLineHeight, 0, 0.001);
    XCTAssertEqualWithAccuracy(paragraphStyle.maximumLineHeight, 0, 0.001);
    XCTAssertNil(baselineOffset);
    XCTAssertEqualWithAccuracy(CGRectGetHeight(boundingRect), font.lineHeight * multiple, 0.5);
}

- (void)testRelativeLineHeightDoesNotCompressBelowNaturalWithoutBaselineOffset
{
    UIFont *font = [UIFont systemFontOfSize:48 weight:UIFontWeightMedium];
    // A typical caption-style value — a sub-1 multiple. It must scale the natural line height
    // (0.9x), never resolve to font.pointSize and add a negative baseline offset that clips the text.
    CGFloat multiple = 0.9;
    SCValdiFont *valdiFont = [[SCValdiFont alloc] initWithFont:font
                                                     textStyle:nil
                                                       maxSize:0
                                                   fontManager:nil];
    SCValdiFontAttributes *fontAttributes = [NSAttributedString fontAttributesWithFont:valdiFont
                                                                                 color:nil
                                                                             textAlign:nil
                                                                            lineHeight:@(multiple)
                                                                  lineHeightAbsolute:nil
                                                                        textDecoration:nil
                                                                         letterSpacing:nil
                                                                         numberOfLines:@1
                                                                          textOverflow:nil];

    NSDictionary<NSAttributedStringKey, id> *attributes = [fontAttributes resolveAttributesWithIsRightToLeft:NO
                                                                                              traitCollection:nil];
    NSParagraphStyle *paragraphStyle = attributes[NSParagraphStyleAttributeName];
    NSNumber *baselineOffset = attributes[NSBaselineOffsetAttributeName];

    XCTAssertEqualWithAccuracy(paragraphStyle.lineHeightMultiple, multiple, 0.001);
    XCTAssertEqualWithAccuracy(paragraphStyle.minimumLineHeight, 0, 0.001);
    XCTAssertEqualWithAccuracy(paragraphStyle.maximumLineHeight, 0, 0.001);
    XCTAssertNil(baselineOffset);
}

- (void)testFontAttributesCenterExplicitCompressedLineHeight
{
    UIFont *font = [UIFont systemFontOfSize:48 weight:UIFontWeightMedium];
    CGFloat lineHeight = 48;
    SCValdiFont *valdiFont = [[SCValdiFont alloc] initWithFont:font
                                                     textStyle:nil
                                                       maxSize:0
                                                   fontManager:nil];
    SCValdiFontAttributes *fontAttributes = [NSAttributedString fontAttributesWithFont:valdiFont
                                                                                 color:nil
                                                                             textAlign:nil
                                                                            lineHeight:nil
                                                                  lineHeightAbsolute:@(lineHeight)
                                                                        textDecoration:nil
                                                                         letterSpacing:nil
                                                                         numberOfLines:@1
                                                                          textOverflow:nil];

    NSDictionary<NSAttributedStringKey, id> *attributes = [fontAttributes resolveAttributesWithIsRightToLeft:NO
                                                                                              traitCollection:nil];
    NSNumber *baselineOffset = attributes[NSBaselineOffsetAttributeName];

    XCTAssertEqualWithAccuracy(baselineOffset.doubleValue, (lineHeight - font.lineHeight) / 2.0, 0.001);
    XCTAssertLessThan(baselineOffset.doubleValue, 0);
}

- (void)testTextFieldPreservesExplicitTextAlignment
{
    SCValdiTextField *textField = [SCValdiTextField new];
    UIFont *font = [UIFont systemFontOfSize:48 weight:UIFontWeightMedium];
    SCValdiFont *valdiFont = [[SCValdiFont alloc] initWithFont:font
                                                     textStyle:nil
                                                       maxSize:0
                                                   fontManager:nil];
    SCValdiFontAttributes *fontAttributes = [NSAttributedString fontAttributesWithFont:valdiFont
                                                                                 color:nil
                                                                             textAlign:@"right"
                                                                            lineHeight:nil
                                                                  lineHeightAbsolute:nil
                                                                        textDecoration:nil
                                                                         letterSpacing:nil
                                                                         numberOfLines:@1
                                                                          textOverflow:nil];

    [textField valdi_setFontAttributes:fontAttributes];
    [textField valdi_setValue:@"4"];
    [textField _updateAttributedTextIfNeeded];

    XCTAssertEqual(textField.textAlignment, NSTextAlignmentRight);
}

- (BOOL)_simulateTapOnView:(UIView *)view atLocation:(CGPoint)location
{
    UIView *hitView = [view hitTest:location withEvent:nil];
    if (!hitView) {
        return NO;
    }

    for (UIGestureRecognizer *gestureRecognizer in hitView.gestureRecognizers) {
        if ([gestureRecognizer isKindOfClass:[SCValdiTapGestureRecognizer class]]) {
            SCValdiTapGestureRecognizer *tapGesture = (SCValdiTapGestureRecognizer *)gestureRecognizer;

            @autoreleasepool {
                id<SCValdiRuntimeProtocol> runtime = self.runtimeManager.mainRuntime;
                [runtime executeMainThreadBatch:^{
                    [tapGesture triggerAtLocation:[hitView convertPoint:location fromView:view] forState:UIGestureRecognizerStateEnded];
                }];
            }

            return YES;
        }
    }

    return NO;
}

- (void)testCanWaitUntilRenderCompleted
{
    [self _assertCanWaitUntilRenderCompleted];
}

- (void)testCanWaitUntilRenderCompletedWithAtomicInitialAutoRenderState
{
    [self.runtimeManager updateConfiguration:^(SCValdiConfiguration *configuration) {
        configuration.enableAtomicInitialAutoRenderState = YES;
    }];

    [self _assertCanWaitUntilRenderCompleted];
}

- (void)_assertCanWaitUntilRenderCompleted
{
    __block id<SCValdiContextProtocol> context;
    [self getRuntimeUsingBatch:NO withBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"" scrollable:NO entries:@[]];
        SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {}];
        context = [runtime createContextWithViewClass:[SCCValdiTestIntegrationTests class] viewModel:viewModel componentContext:componentContext];
    }];

    XCTAssertNil(context.rootViewNode);

    [context waitUntilRenderCompletedSyncWithFlush:YES];

    XCTAssertNotNil(context.rootViewNode);
}

- (id<SCValdiContextProtocol>)_createTestIntegrationContext
{
    __block id<SCValdiContextProtocol> context;
    [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"" scrollable:NO entries:@[]];
        SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {}];
        context = [runtime createContextWithViewClass:[SCCValdiTestIntegrationTests class] viewModel:viewModel componentContext:componentContext];
    }];
    return context;
}

- (void)testContextAccessibilityIsOffWithoutTheTweak
{
    XCTAssertFalse([self _createTestIntegrationContext].enableAccessibility);
}

- (void)testContextAccessibilityDefaultsFromTheTweak
{
    [self.runtimeManager updateConfiguration:^(SCValdiConfiguration *configuration) {
        configuration.tweakOverrides = @{@"VALDI_ENABLE_ACCESSIBILITY_TRAITS" : @YES};
    }];

    XCTAssertTrue([self _createTestIntegrationContext].enableAccessibility);
}

- (void)testCanExploreViewNodeTree
{
    __block id<SCValdiContextProtocol> context;
    [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:NO entries:@[]];
        SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {}];
        context = [runtime createContextWithViewClass:[SCCValdiTestIntegrationTests class] viewModel:viewModel componentContext:componentContext];
    }];
    [context waitUntilRenderCompletedSyncWithFlush:YES];

    id<SCValdiViewNodeProtocol> rootViewNode = context.rootViewNode;
    XCTAssertNotNil(rootViewNode);

    NSArray<id<SCValdiViewNodeProtocol>> *children = [rootViewNode children];

    XCTAssertEqual(2, children.count);
    id<SCValdiViewNodeProtocol> headerLabel = [children firstObject];

    id value = [headerLabel valueForValdiAttribute:@"value"];
    XCTAssertEqualObjects(@"Hello World!", value);
}

- (void)testCanInflateView
{
    __block SCCValdiTestIntegrationTests *rootView;
    [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:YES entries:@[]];
        SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {}];
        rootView = [[SCCValdiTestIntegrationTests alloc] initWithViewModel:viewModel componentContext:componentContext runtime:self.runtime];
    }];

    XCTAssertNotNil(rootView.valdiContext);
    [rootView.valdiContext waitUntilRenderCompletedSyncWithFlush:YES];

    XCTAssertNotNil(rootView.valdiViewNode);
    XCTAssertEqualObjects(@[], rootView.subviews);

    rootView.frame = CGRectMake(0, 0, 400, 800);
    [rootView layoutIfNeeded];

    XCTAssertNotEqualObjects(@[], rootView.subviews);
    XCTAssertEqual(2, rootView.subviews.count);

    SCValdiLabel *firstSubview = rootView.subviews[0];
    XCTAssertEqual([SCValdiLabel class], [firstSubview class]);

    SCValdiView *secondSubview = rootView.subviews[1];
    XCTAssertEqual([SCValdiView class], [secondSubview class]);

    SCValdiScrollView *scrollView = [secondSubview.subviews firstObject];
    XCTAssertEqual([SCValdiScrollView class], [scrollView class]);

    XCTAssertEqualObjects(@"Hello World!", firstSubview.text);
}

- (void)testDoesntTrackObjCReferencesWhenDisabled
{
    __block SCCValdiTestIntegrationTests *rootView;
    [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:YES entries:@[]];
        SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {}];
        rootView = [[SCCValdiTestIntegrationTests alloc] initWithViewModel:viewModel componentContext:componentContext runtime:self.runtime];
    }];

    XCTAssertNotNil(rootView.valdiContext);
    [rootView.valdiContext waitUntilRenderCompletedSyncWithFlush:YES];

    NSArray<id> *objcReferences = rootView.valdiContext.trackedObjCReferences;
    XCTAssertNil(objcReferences);
}

- (void)testCanTrackObjCReferences
{
    [self.runtimeManager updateConfiguration:^(SCValdiConfiguration *configuration) {
        configuration.enableReferenceTracking = YES;
    }];

    SCCValdiTestListenerImpl *listenerImpl = [SCCValdiTestListenerImpl new];
    SCCValdiTestContextOnTapBlock onTap = [^(double index) {} copy];

    __block SCCValdiTestIntegrationTests *rootView;
    @autoreleasepool {
        [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
            SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:YES entries:@[]];
            SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:listenerImpl onTap:onTap];
            rootView = [[SCCValdiTestIntegrationTests alloc] initWithViewModel:viewModel componentContext:componentContext runtime:self.runtime];
        }];

        id<SCValdiContextProtocol> valdiContext = rootView.valdiContext;
        XCTAssertNotNil(valdiContext);
        [valdiContext waitUntilRenderCompletedSyncWithFlush:YES];

        NSArray<id> *objcReferences = valdiContext.trackedObjCReferences;
        XCTAssertNotNil(objcReferences);

        XCTAssertTrue([objcReferences containsObject:listenerImpl]);
        XCTAssertTrue([objcReferences containsObject:onTap]);

        [valdiContext destroy];

        [self.runtimeManager.mainRuntime dispatchOnJSQueueWithBlock:^{
            // Flush JS queue
        }
                                                               sync:YES
                                                        attribution:@"test.runtime.flushJSQueue"];

        // Get references again
        objcReferences = valdiContext.trackedObjCReferences;
        XCTAssertNotNil(objcReferences);
        XCTAssertEqual(0, objcReferences.count);
    }

    XCTAssertEqual(1, CFGetRetainCount((__bridge CFTypeRef)(listenerImpl)));
    XCTAssertEqual(1, CFGetRetainCount((__bridge CFTypeRef)(onTap)));
}

- (void)testGesturePrewarmEnabledByDefault
{
    // Killswitch default: prewarm is on unless a configuration disables it.
    XCTAssertTrue(self.runtimeManager.gesturePrewarmEnabled);
}

- (void)testGesturePrewarmReflectsConfiguration
{
    [self.runtimeManager updateConfiguration:^(SCValdiConfiguration *configuration) {
        configuration.enableGesturePrewarm = NO;
    }];
    XCTAssertFalse(self.runtimeManager.gesturePrewarmEnabled);

    [self.runtimeManager updateConfiguration:^(SCValdiConfiguration *configuration) {
        configuration.enableGesturePrewarm = YES;
    }];
    XCTAssertTrue(self.runtimeManager.gesturePrewarmEnabled);
}

- (void)testAtomicInitialAutoRenderStateDisabledByDefault
{
    XCTAssertFalse([SCValdiConfiguration new].enableAtomicInitialAutoRenderState);
}

- (void)testCanHandleTap
{
    NSMutableArray<NSNumber *> *tappedCards = [NSMutableArray new];
    __block SCCValdiTestIntegrationTests *rootView;
    [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        NSArray<SCCValdiTestEntry *> *entries = @[
            [[SCCValdiTestEntry alloc] initWithColor:@"black" text:@"First"],
            [[SCCValdiTestEntry alloc] initWithColor:@"black" text:@"Second"],
            [[SCCValdiTestEntry alloc] initWithColor:@"black" text:@"Last"],
        ];
        SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:NO entries:entries];
        SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {
            @synchronized (tappedCards) {
                [tappedCards addObject:@(index)];
            }
        }];
        rootView = [[SCCValdiTestIntegrationTests alloc] initWithViewModel:viewModel componentContext:componentContext runtime:self.runtime];
    }];

    XCTAssertNotNil(rootView.valdiContext);
    [rootView.valdiContext waitUntilRenderCompletedSyncWithFlush:YES];

    rootView.frame = CGRectMake(0, 0, 400, 800);
    [rootView layoutSubviews];

    [self _simulateTapOnView:rootView atLocation:CGPointMake(196, 62)];

    @synchronized (tappedCards) {
        XCTAssertEqual(1, tappedCards.count);
        XCTAssertEqualObjects(@(0), tappedCards[0]);
    }

    [self _simulateTapOnView:rootView atLocation:CGPointMake(196, 79)];

    @synchronized (tappedCards) {
        XCTAssertEqual(2, tappedCards.count);
        XCTAssertEqualObjects(@(1), tappedCards[1]);
    }

    [self _simulateTapOnView:rootView atLocation:CGPointMake(196, 97)];

    @synchronized (tappedCards) {
        XCTAssertEqual(3, tappedCards.count);
        XCTAssertEqualObjects(@(2), tappedCards[2]);
    }
}

- (void)testCanMeasureContext
{
    __block id<SCValdiContextProtocol> context;
    [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        NSArray<SCCValdiTestEntry *> *entries = @[
            [[SCCValdiTestEntry alloc] initWithColor:@"black" text:@"First"],
            [[SCCValdiTestEntry alloc] initWithColor:@"black" text:@"Second"],
            [[SCCValdiTestEntry alloc] initWithColor:@"black" text:@"Last"],

        ];
        SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:NO entries:entries];
        SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {
        }];
        context = [runtime createContextWithViewClass:[SCCValdiTestIntegrationTests class] viewModel:viewModel componentContext:componentContext];
    }];

    [context waitUntilRenderCompletedSyncWithFlush:YES];

    CGSize size;

    {
        context.useLegacyMeasureBehavior = NO;

        size = [context measureLayoutWithMaxSize:CGSizeMake(CGFLOAT_MAX, CGFLOAT_MAX) direction:SCValdiLayoutDirectionLTR];

        XCTAssertEqualWithAccuracy(108.67, size.width, 0.5);
        XCTAssertEqualWithAccuracy(122.33, size.height, 0.5);

        size = [context measureLayoutWithMaxSize:CGSizeMake(500, CGFLOAT_MAX) direction:SCValdiLayoutDirectionLTR];

        XCTAssertEqualWithAccuracy(108.67, size.width, 0.5);
        XCTAssertEqualWithAccuracy(122.33, size.height, 0.5);

        size = [context measureLayoutWithMaxSize:CGSizeMake(80, CGFLOAT_MAX) direction:SCValdiLayoutDirectionLTR];

        XCTAssertEqualWithAccuracy(72.67, size.width, 0.5);
        XCTAssertEqualWithAccuracy(139.0, size.height, 0.5);

        size = [context measureLayoutWithMaxSize:CGSizeMake(80, 100) direction:SCValdiLayoutDirectionLTR];

        XCTAssertEqualWithAccuracy(75.67, size.width, 0.5);
        XCTAssertEqualWithAccuracy(100.0, size.height, 0.5);
    }

    {
        context.useLegacyMeasureBehavior = YES;

        size = [context measureLayoutWithMaxSize:CGSizeMake(CGFLOAT_MAX, CGFLOAT_MAX) direction:SCValdiLayoutDirectionLTR];

        XCTAssertEqualWithAccuracy(108.67, size.width, 0.5);
        XCTAssertEqualWithAccuracy(122.33, size.height, 0.5);

        size = [context measureLayoutWithMaxSize:CGSizeMake(500, CGFLOAT_MAX) direction:SCValdiLayoutDirectionLTR];

        XCTAssertEqualWithAccuracy(500.0, size.width, 0.5);
        XCTAssertEqualWithAccuracy(122.33, size.height, 0.5);

        size = [context measureLayoutWithMaxSize:CGSizeMake(80, CGFLOAT_MAX) direction:SCValdiLayoutDirectionLTR];

        XCTAssertEqualWithAccuracy(80.0, size.width, 0.5);
        XCTAssertEqualWithAccuracy(139.0, size.height, 0.5);

        size = [context measureLayoutWithMaxSize:CGSizeMake(80, 100) direction:SCValdiLayoutDirectionLTR];

        XCTAssertEqualWithAccuracy(80.0, size.width, 0.5);
        XCTAssertEqualWithAccuracy(100.0, size.height, 0.5);
    }
}

- (void)testCanUpdateAttributeThroughViewNode
{
    __block SCCValdiTestIntegrationTests *rootView;
    [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:NO entries:@[]];
        SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {}];
        rootView = [[SCCValdiTestIntegrationTests alloc] initWithViewModel:viewModel componentContext:componentContext runtime:self.runtime];
    }];

    [rootView.valdiContext waitUntilRenderCompletedSyncWithFlush:YES];

    rootView.frame = CGRectMake(0, 0, 400, 800);
    [rootView layoutIfNeeded];

    SCValdiLabel *titleView = [rootView.subviews firstObject];
    XCTAssertNotNil(titleView);
    XCTAssertEqual([SCValdiLabel class], [titleView class]);

    XCTAssertEqualObjects(@"Hello World!", titleView.text);

    XCTAssertNotNil(titleView.valdiViewNode);

    [titleView.valdiViewNode setValue:@"Welcome to Unit Test!" forValdiAttribute:@"value"];
    [titleView layoutIfNeeded];

    XCTAssertEqualObjects(@"Welcome to Unit Test!", titleView.text);
}

- (void)testCustomUnderlineStyleParser
{
    NSError *error = nil;
    SCValdiCustomUnderlineStyle *style = [SCValdiCustomUnderlineStyle styleWithString:@"1 1 1 -2" error:&error];

    XCTAssertNotNil(style);
    XCTAssertNil(error);
    XCTAssertEqualWithAccuracy(1.0, style.height, 0.0001);
    XCTAssertEqualWithAccuracy(1.0, style.onWidth, 0.0001);
    XCTAssertEqualWithAccuracy(1.0, style.offWidth, 0.0001);
    XCTAssertEqualWithAccuracy(-2.0, style.offset, 0.0001);
    XCTAssertTrue(style.patterned);

    style = [SCValdiCustomUnderlineStyle styleWithString:@"1 0 0 -2" error:&error];
    XCTAssertNotNil(style);
    XCTAssertFalse(style.patterned);

    XCTAssertNil([SCValdiCustomUnderlineStyle styleWithString:@"1 1 1 -2 3" error:&error]);
    XCTAssertNotNil(error);
    XCTAssertNil([SCValdiCustomUnderlineStyle styleWithString:@"0 1 1 -2" error:&error]);
    XCTAssertNotNil(error);
    XCTAssertNil([SCValdiCustomUnderlineStyle styleWithString:@"1 0 1 -2" error:&error]);
    XCTAssertNotNil(error);
    XCTAssertNil([SCValdiCustomUnderlineStyle styleWithString:@"1 -1 1 -2" error:&error]);
    XCTAssertNotNil(error);
    XCTAssertNil([SCValdiCustomUnderlineStyle styleWithString:@"1 nope 1 -2" error:&error]);
    XCTAssertNotNil(error);
}

- (void)testCanSetCustomUnderlineStyleThroughViewNode
{
    __block SCCValdiTestIntegrationTests *rootView;
    [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:NO entries:@[]];
        SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {}];
        rootView = [[SCCValdiTestIntegrationTests alloc] initWithViewModel:viewModel componentContext:componentContext runtime:self.runtime];
    }];

    [rootView.valdiContext waitUntilRenderCompletedSyncWithFlush:YES];

    rootView.frame = CGRectMake(0, 0, 400, 800);
    [rootView layoutIfNeeded];

    SCValdiLabel *titleView = [rootView.subviews firstObject];
    XCTAssertNotNil(titleView);
    XCTAssertEqual([SCValdiLabel class], [titleView class]);

    [titleView.valdiViewNode setValue:@"1 1 1 -2" forValdiAttribute:@"customUnderlineStyle"];
    [titleView layoutIfNeeded];

    SCValdiCustomUnderlineStyle *style = [titleView valueForKey:@"customUnderlineStyle"];
    XCTAssertNotNil(style);
    XCTAssertEqual([SCValdiCustomUnderlineStyle class], [style class]);
    XCTAssertEqualWithAccuracy(1.0, style.height, 0.0001);
    XCTAssertEqualWithAccuracy(1.0, style.onWidth, 0.0001);
    XCTAssertEqualWithAccuracy(1.0, style.offWidth, 0.0001);
    XCTAssertEqualWithAccuracy(-2.0, style.offset, 0.0001);
}

- (void)testDestroysViewOnDealloc
{
    __block SCCValdiTestIntegrationTests *rootView;

    @autoreleasepool {
        [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
            SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:NO entries:@[]];
            SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {}];
            rootView = [[SCCValdiTestIntegrationTests alloc] initWithViewModel:viewModel componentContext:componentContext runtime:self.runtime];
        }];
    }

    id<SCValdiContextProtocol> valdiContext = rootView.valdiContext;

    XCTAssertNotNil(valdiContext);
    @autoreleasepool {
        [valdiContext waitUntilRenderCompletedSyncWithFlush:YES];
    }

    XCTAssertFalse(valdiContext.destroyed);

    rootView = nil;

    XCTAssertTrue(valdiContext.destroyed);
}

- (void)testCanSetDeferredRootView
{
    __block id<SCValdiContextProtocol> valdiContext;

    @autoreleasepool {
        [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
            SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:NO entries:@[]];
            SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {}];
            valdiContext = [runtime createContextWithViewClass:[SCCValdiTestIntegrationTests class] viewModel:viewModel componentContext:componentContext];
        }];
    }

    CGSize layoutSize = CGSizeMake(400, 800);

    [valdiContext waitUntilRenderCompletedSyncWithFlush:YES];
    [valdiContext setLayoutSize:layoutSize direction:SCValdiLayoutDirectionLTR];

    id<SCValdiViewNodeProtocol> rootViewNode = valdiContext.rootViewNode;
    id<SCValdiViewNodeProtocol> scrollViewNode = [[rootViewNode children] firstObject];

    XCTAssertNotNil(rootViewNode);
    XCTAssertNotNil(scrollViewNode);

    XCTAssertNil(rootViewNode.view);
    XCTAssertNil(scrollViewNode.view);

    SCValdiRootView *rootView = [[SCValdiRootView alloc] initWithoutValdiContext];
    rootView.enableViewInflationWhenInvisible = YES;
    rootView.frame = CGRectMake(0, 0, layoutSize.width, layoutSize.height);

    valdiContext.rootValdiView = rootView;

    XCTAssertEqual(rootView, rootViewNode.view);
    XCTAssertNotNil(scrollViewNode.view);

    valdiContext.rootValdiView = nil;

    XCTAssertNil(rootViewNode.view);
    XCTAssertNil(scrollViewNode.view);

    valdiContext.rootValdiView = rootView;

    XCTAssertEqual(rootView, rootViewNode.view);

    [valdiContext destroy];
}

- (void)testDeferredRootViewDoesntDestroyContext
{
    __block id<SCValdiContextProtocol> valdiContext;

    @autoreleasepool {
        [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
            SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:NO entries:@[]];
            SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {}];
            valdiContext = [runtime createContextWithViewClass:[SCCValdiTestIntegrationTests class] viewModel:viewModel componentContext:componentContext];
        }];
    }

    [valdiContext waitUntilRenderCompletedSyncWithFlush:YES];

    CGSize layoutSize = CGSizeMake(400, 800);

    [valdiContext setLayoutSize:layoutSize direction:SCValdiLayoutDirectionLTR];

    id<SCValdiViewNodeProtocol> rootViewNode = valdiContext.rootViewNode;
    id<SCValdiViewNodeProtocol> scrollViewNode = [[rootViewNode children] firstObject];

    XCTAssertNotNil(rootViewNode);
    XCTAssertNotNil(scrollViewNode);

    XCTAssertNil(rootViewNode.view);
    XCTAssertNil(scrollViewNode.view);

    @autoreleasepool {
        SCValdiRootView *rootView = [[SCValdiRootView alloc] initWithoutValdiContext];
        rootView.enableViewInflationWhenInvisible = YES;
        rootView.frame = CGRectMake(0, 0, layoutSize.width, layoutSize.height);

        valdiContext.rootValdiView = rootView;

        XCTAssertEqual(rootView, rootViewNode.view);
        XCTAssertNotNil(scrollViewNode.view);
    }

    XCTAssertFalse(valdiContext.destroyed);
}

- (void)testGetAllModuleHashes
{
    // Runtime startup may already have initialized other bundles by now (seen on slow CI
    // runners), so only the test's own module is guaranteed to be absent.
    NSDictionary<NSString*, NSString*>* hashesBeforeLoadingView = [self.runtimeManager.mainRuntime getAllModuleHashes];
    XCTAssertNil(hashesBeforeLoadingView[@"valdi_test"]);

    // Load a view
    __block SCCValdiTestIntegrationTests *rootView;
    [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        SCCValdiTestViewModel *viewModel = [[SCCValdiTestViewModel alloc] initWithHeaderTitle:@"Hello World!" scrollable:YES entries:@[]];
        SCCValdiTestContext *componentContext = [[SCCValdiTestContext alloc] initWithListener:[SCCValdiTestListenerImpl new] onTap:^(double index) {}];
        rootView = [[SCCValdiTestIntegrationTests alloc] initWithViewModel:viewModel componentContext:componentContext runtime:self.runtime];
    }];
    [rootView.valdiContext waitUntilRenderCompletedSyncWithFlush:YES];
    rootView.frame = CGRectMake(0, 0, 400, 800);
    [rootView layoutIfNeeded];

    // Check that the valdi_test module is loaded
    NSDictionary<NSString*, NSString*>* hashes = [self.runtimeManager.mainRuntime getAllModuleHashes];
    XCTAssertGreaterThan(hashes.count, 0);
    XCTAssertNotNil(hashes[@"valdi_test"]);
}

// Test clearCaches behavior in rasterizeImage of SCValdiImageFilter.mm
// clearCaches should be called less often than rasterizeImage, such that
// clearCaches should only trigger if there were no recent calls to postprocessImage
//
// Make multiple calls to rasterizeImage (through postprocessImage) and check:
// 1) clearCaches was called at least once
// 2) clearCaches call count is less than rasterizeImage call count
- (void)testClearCIContextCache
{
    // Programmatically create a dummy image for postprocessImage
    Valdi::Ref<Valdi::ImageFilter> filter = Valdi::makeShared<Valdi::ImageFilter>();
    UIImage *testUIImage = [self _generateImage];
    SCValdiImage *testValdiImage = [SCValdiImage imageWithUIImage:testUIImage];

    // postprocessImage needs to run on the same DispatchQueue thread
    // as caller or Valdi::DispatchQueue::getCurrent() will be invalid.
    // Create a local DispatchQueue for all calls to run on.
    Valdi::Ref<Valdi::DispatchQueue> queueRef = Valdi::makeShared<Valdi::GCDDispatchQueue>(
        STRING_LITERAL("testClearCIContextCache Queue"), Valdi::ThreadQoSClassNormal);

    // Use an AsyncGroup to wait for rasterizeImage's async calls to finish
    auto group = Valdi::makeShared<Valdi::AsyncGroup>();

    __block int clearCachesCallCount = 0;
    CIContext* mockCIContext = OCMClassMock([CIContext class]);
    OCMStub([mockCIContext clearCaches]).andDo(^(NSInvocation *invocation) {
            ++clearCachesCallCount;
            group->leave();
        });

    Valdi::DispatchFunction dispatchFn = [&testValdiImage, &filter, &mockCIContext, &group]() {
        ValdiIOS::postprocessImage(testValdiImage, filter, mockCIContext);
        group->enter();
    };

    static constexpr int arbitraryProcessCount = 5;
    for (int processQueued = 0; processQueued < arbitraryProcessCount; ++processQueued)
    {
        queueRef->sync(dispatchFn);
        // Simulate a delay between continuous rasterizeImage calls
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    // Wait for arbitrary time period longer than rasterizeImage's clear threshold
    // It is not necessary (nor should it be possible) for enter/leave count to match
    group->blockingWaitWithTimeout(std::chrono::seconds(5));

    XCTAssertGreaterThan(clearCachesCallCount, 0);
    XCTAssertLessThan(clearCachesCallCount, arbitraryProcessCount);
}

- (UIImage *)_generateImage
{
    UIColor *fillColor = [UIColor whiteColor];
    CGSize size = CGSizeMake(1, 1);
    UIGraphicsBeginImageContextWithOptions(size, YES, 0);
    CGContextRef context = UIGraphicsGetCurrentContext();
    [fillColor setFill];
    CGContextFillRect(context, CGRectMake(0, 0, 1, 1));
    UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return image;
}

- (void)testInvokeWithJSRuntimeProvider
{
    XCTestExpectation *expectation = [self expectationWithDescription:@"invokeWithJSRuntimeProvider completes"];
    
    // Use getRuntimeUsingBatch:NO so we're not inside executeMainThreadBatch. Otherwise the runtime
    // may run the dispatched block synchronously on the main thread (ScheduleTypeDefault), and with
    // async_strict_mode the resolution (functionWithJSRuntime:) would assert for being on main thread.
    [self getRuntimeUsingBatch:NO withBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        // Test the new invokeWithJSRuntimeProvider method
        [SCCValdiTestMakeTestObject invokeWithJSRuntimeProvider:^id<SCValdiJSRuntime> {
            return [runtime jsRuntime];
        } completionHandler:^(id<SCCValdiTestITestObject> testObject) {
            XCTAssertNotNil(testObject, @"Test object should not be nil");
            
            // Test that the object works and returns correct values
            double result1 = [testObject addWithValue:10.0];
            XCTAssertEqual(result1, 10.0, @"First add should return 10");
            
            double result2 = [testObject addWithValue:32.0];
            XCTAssertEqual(result2, 42.0, @"Second add should return 42 (10 + 32)");
            
            [expectation fulfill];
        }];
    }];
    
    [self waitForExpectations:@[expectation] timeout:5.0];
}

- (void)testResolvingExportedFunctionOnMainThreadTriggersAssertionFailure
{
    // valdi_test has async_strict_mode enabled. Resolving (functionWithJSRuntime:) from the main thread
    // must trigger an assertion (to avoid ANRs). NSAssert raises NSInternalInconsistencyException.
    XCTestExpectation *expectation = [self expectationWithDescription:@"resolution from main thread triggers assertion"];
    __block id<SCValdiRuntimeProtocol> capturedRuntime = nil;

    [self getRuntimeWithBlock:^(id<SCValdiRuntimeProtocol> runtime) {
        capturedRuntime = runtime;
    }];

    XCTAssertNotNil(capturedRuntime);
    dispatch_async(dispatch_get_main_queue(), ^{
        @try {
            (void)[SCCValdiTestMakeTestObject functionWithJSRuntime:[capturedRuntime jsRuntime]];
            XCTFail(@"Expected resolution from main thread to trigger an assertion (NSInternalInconsistencyException)");
        } @catch (NSException *exception) {
            XCTAssertTrue([exception.name isEqualToString:NSInternalInconsistencyException],
                         @"Expected NSInternalInconsistencyException, got %@", exception.name);
            [expectation fulfill];
        }
    });

    [self waitForExpectations:@[expectation] timeout:5.0];
}

- (void)testPrepareForPoolReuseResetsTransform
{
    // valdi_prepareForPoolReuse is called unconditionally by the pool infrastructure
    // on every recycled view. Verify it resets a stale CALayer transform — the
    // scenario that occurs when a transform animation is cancelled mid-flight:
    // the Valdi animation system sets the model value to the target before the
    // CAAnimation starts, so cancellation snaps the layer to that model value.
    UIView *view = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 200, 44)];
    view.layer.transform = CATransform3DMakeTranslation(-216, 0, 0);
    XCTAssertFalse(CATransform3DIsIdentity(view.layer.transform));

    [view valdi_prepareForPoolReuse];

    XCTAssertTrue(CATransform3DIsIdentity(view.layer.transform));
}

- (void)testPrepareForPoolReusePreservesNormalAnimations
{
    // Normal active animations (visible in animationKeys) are left for
    // willEnqueueViewToPool to handle via its dispatch_async deferral path.
    UIView *view = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 200, 44)];
    CABasicAnimation *anim = [CABasicAnimation animationWithKeyPath:@"transform"];
    anim.toValue = [NSValue valueWithCATransform3D:CATransform3DMakeTranslation(-216, 0, 0)];
    anim.duration = 5.0;
    [view.layer addAnimation:anim forKey:@"transform"];
    XCTAssertGreaterThan(view.layer.animationKeys.count, 0u);

    [view valdi_prepareForPoolReuse];

    XCTAssertGreaterThan(view.layer.animationKeys.count, 0u);
    XCTAssertTrue(CATransform3DIsIdentity(view.layer.transform));
}

- (void)testLabelAllowsPoolReentry
{
    SCValdiLabel *label = [[SCValdiLabel alloc] initWithFrame:CGRectMake(0, 0, 200, 44)];
    XCTAssertTrue([label willEnqueueIntoValdiPool]);
}

- (void)testSystemForegroundNotificationTriggersResume
{
    // Force initialization so notification observers are registered.
    (void)self.runtimeManager.mainRuntime;

    id partialMock = OCMPartialMock(self.runtimeManager);
    OCMExpect([partialMock _willEnterForeground]);

    [[NSNotificationCenter defaultCenter] postNotificationName:UIApplicationWillEnterForegroundNotification object:nil];

    OCMVerifyAll(partialMock);
    [partialMock stopMocking];
}

- (void)testSystemBackgroundNotificationTriggersPause
{
    (void)self.runtimeManager.mainRuntime;

    id partialMock = OCMPartialMock(self.runtimeManager);
    OCMExpect([partialMock _didEnterBackground]);

    [[NSNotificationCenter defaultCenter] postNotificationName:UIApplicationDidEnterBackgroundNotification object:nil];

    OCMVerifyAll(partialMock);
    [partialMock stopMocking];
}

@end

#pragma clang diagnostic pop
