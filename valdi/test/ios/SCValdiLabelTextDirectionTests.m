//
//  SCValdiLabelTextDirectionTests.m
//  valdi-ios
//
//  The label's textDirection attribute sets the paragraph base writing direction, so a name in
//  another script at the start of localized copy does not flip the whole paragraph.
//

#import <CoreText/CoreText.h>
#import <XCTest/XCTest.h>

#import "valdi/ios/Text/SCValdiFontAttributes.h"
#import "valdi/ios/Views/SCValdiLabel.h"
#import "valdi_core/SCValdiViewNodeProtocol.h"
#import "valdi_core/UIView+ValdiObjects.h"

@interface SCValdiLabel (TextDirectionTests)
+ (NSWritingDirection)valdi_writingDirectionForTextDirection:(NSString *)textDirection isRightToLeft:(BOOL)isRightToLeft;
+ (NSTextAlignment)valdi_resolvedAlignment:(NSTextAlignment)alignment isRightToLeft:(BOOL)isRightToLeft;
- (BOOL)valdi_setTextDirection:(NSString *)textDirection;
- (void)valdi_setText:(id)textValue;
- (void)valdi_setFontAttributes:(SCValdiFontAttributes *)fontAttributes;
- (void)_updateAttributedTextIfNeeded;
- (void)valdi_layoutDirectionDidChange:(BOOL)isRightToLeft;
@end

/// Stands in for the view node: the label only reads the resolved layout direction.
@interface SCValdiLabelTextDirectionFakeViewNode : NSObject
@property (nonatomic, assign) BOOL isRightToLeft;
@end

@implementation SCValdiLabelTextDirectionFakeViewNode
@end

// An Arabic name first, followed by English copy.
static NSString *const kRtlFirstText = @"محمد, Sara and 3 others";

static SCValdiFontAttributes *FontAttributesWithAlignment(NSTextAlignment alignment);

@interface SCValdiLabelTextDirectionTests : XCTestCase
@end

@implementation SCValdiLabelTextDirectionTests

static SCValdiFontAttributes *FontAttributes(NSParagraphStyle *paragraphStyle)
{
    NSMutableDictionary *attributes = [@{NSFontAttributeName : [UIFont systemFontOfSize:14]} mutableCopy];
    if (paragraphStyle) {
        attributes[NSParagraphStyleAttributeName] = paragraphStyle;
    }
    return [[SCValdiFontAttributes alloc] initWithAttributes:attributes
                                                        font:nil
                                                       color:[UIColor blackColor]
                                                textAligment:NSTextAlignmentNatural
                                               numberOfLines:0
                                               lineBreakMode:NSLineBreakByWordWrapping
                                        needAttributedString:NO];
}

- (SCValdiLabel *)labelWithTextDirection:(NSString *)textDirection paragraphStyle:(NSParagraphStyle *)paragraphStyle
{
    SCValdiLabel *label = [[SCValdiLabel alloc] initWithFrame:CGRectMake(0, 0, 300, 100)];
    [label valdi_setFontAttributes:FontAttributes(paragraphStyle)];
    [label valdi_setText:kRtlFirstText];
    if (textDirection) {
        XCTAssertTrue([label valdi_setTextDirection:textDirection]);
    }
    [label _updateAttributedTextIfNeeded];
    return label;
}

- (NSParagraphStyle *)renderedParagraphStyleOfLabel:(SCValdiLabel *)label
{
    XCTAssertNotNil(label.attributedText, @"label should render attributed text");
    return [label.attributedText attribute:NSParagraphStyleAttributeName atIndex:0 effectiveRange:NULL];
}

- (void)testExplicitDirectionsSetBaseWritingDirection
{
    SCValdiLabel *ltr = [self labelWithTextDirection:@"ltr" paragraphStyle:nil];
    SCValdiLabel *rtl = [self labelWithTextDirection:@"rtl" paragraphStyle:nil];

    XCTAssertEqual([self renderedParagraphStyleOfLabel:ltr].baseWritingDirection, NSWritingDirectionLeftToRight);
    XCTAssertEqual([self renderedParagraphStyleOfLabel:rtl].baseWritingDirection, NSWritingDirectionRightToLeft);
}

- (void)testLayoutFollowsTheLayoutDirection
{
    XCTAssertEqual([SCValdiLabel valdi_writingDirectionForTextDirection:@"layout" isRightToLeft:NO],
                   NSWritingDirectionLeftToRight);
    XCTAssertEqual([SCValdiLabel valdi_writingDirectionForTextDirection:@"layout" isRightToLeft:YES],
                   NSWritingDirectionRightToLeft);
}

- (void)testExplicitDirectionsIgnoreTheLayoutDirection
{
    XCTAssertEqual([SCValdiLabel valdi_writingDirectionForTextDirection:@"ltr" isRightToLeft:YES],
                   NSWritingDirectionLeftToRight);
    XCTAssertEqual([SCValdiLabel valdi_writingDirectionForTextDirection:@"rtl" isRightToLeft:NO],
                   NSWritingDirectionRightToLeft);
}

- (void)testAutoAndUnknownKeepTheNaturalDirection
{
    XCTAssertEqual([SCValdiLabel valdi_writingDirectionForTextDirection:@"auto" isRightToLeft:YES],
                   NSWritingDirectionNatural);
    XCTAssertEqual([SCValdiLabel valdi_writingDirectionForTextDirection:nil isRightToLeft:YES],
                   NSWritingDirectionNatural);
}

- (void)testLayoutModeRendersWithTheViewNodeDirection
{
    SCValdiLabel *label = [self labelWithTextDirection:@"layout" paragraphStyle:nil];

    // No view node in a unit test, so the layout direction is left to right.
    XCTAssertEqual([self renderedParagraphStyleOfLabel:label].baseWritingDirection, NSWritingDirectionLeftToRight);
}

- (void)testAutoKeepsPlainTextRendering
{
    SCValdiLabel *label = [self labelWithTextDirection:@"auto" paragraphStyle:nil];

    XCTAssertEqualObjects(label.text, kRtlFirstText);
    NSParagraphStyle *style = [label.attributedText attribute:NSParagraphStyleAttributeName atIndex:0 effectiveRange:NULL];
    XCTAssertEqual(style.baseWritingDirection, NSWritingDirectionNatural);
}

- (void)testResetRestoresPlainTextRendering
{
    SCValdiLabel *label = [self labelWithTextDirection:@"rtl" paragraphStyle:nil];
    XCTAssertTrue([label valdi_setTextDirection:nil]);
    [label _updateAttributedTextIfNeeded];

    XCTAssertEqualObjects(label.text, kRtlFirstText);
}

- (void)testInvalidValueIsRejectedAndKeepsTheCurrentMode
{
    SCValdiLabel *label = [self labelWithTextDirection:@"rtl" paragraphStyle:nil];

    XCTAssertFalse([label valdi_setTextDirection:@"sideways"]);
    [label _updateAttributedTextIfNeeded];

    XCTAssertEqual([self renderedParagraphStyleOfLabel:label].baseWritingDirection, NSWritingDirectionRightToLeft);
}

- (void)testSwitchingModesReRenders
{
    SCValdiLabel *label = [self labelWithTextDirection:@"ltr" paragraphStyle:nil];

    XCTAssertTrue([label valdi_setTextDirection:@"rtl"]);
    [label _updateAttributedTextIfNeeded];

    XCTAssertEqual([self renderedParagraphStyleOfLabel:label].baseWritingDirection, NSWritingDirectionRightToLeft);
}

- (void)testExistingParagraphStyleIsPreserved
{
    NSMutableParagraphStyle *style = [NSMutableParagraphStyle new];
    style.alignment = NSTextAlignmentCenter;

    SCValdiLabel *label = [self labelWithTextDirection:@"ltr" paragraphStyle:style];
    NSParagraphStyle *rendered = [self renderedParagraphStyleOfLabel:label];

    XCTAssertEqual(rendered.baseWritingDirection, NSWritingDirectionLeftToRight);
    XCTAssertEqual(rendered.alignment, NSTextAlignmentCenter);
}

#pragma mark - Layout direction changes

- (SCValdiLabel *)layoutLabelWithRightToLeft:(BOOL)isRightToLeft
{
    SCValdiLabel *label = [[SCValdiLabel alloc] initWithFrame:CGRectMake(0, 0, 300, 100)];
    SCValdiLabelTextDirectionFakeViewNode *node = [SCValdiLabelTextDirectionFakeViewNode new];
    node.isRightToLeft = isRightToLeft;
    label.valdiViewNode = (id<SCValdiViewNodeProtocol>)node;
    [label valdi_setFontAttributes:FontAttributes(nil)];
    [label valdi_setText:kRtlFirstText];
    XCTAssertTrue([label valdi_setTextDirection:@"layout"]);
    [label _updateAttributedTextIfNeeded];
    return label;
}

- (void)testLayoutModeRendersRightToLeftWhenTheViewNodeIsRightToLeft
{
    SCValdiLabel *label = [self layoutLabelWithRightToLeft:YES];

    XCTAssertEqual([self renderedParagraphStyleOfLabel:label].baseWritingDirection, NSWritingDirectionRightToLeft);
}

- (void)testLayoutModeReRendersWhenTheLayoutDirectionChanges
{
    SCValdiLabel *label = [self layoutLabelWithRightToLeft:NO];
    XCTAssertEqual([self renderedParagraphStyleOfLabel:label].baseWritingDirection, NSWritingDirectionLeftToRight);

    ((SCValdiLabelTextDirectionFakeViewNode *)label.valdiViewNode).isRightToLeft = YES;
    [label valdi_layoutDirectionDidChange:YES];
    [label _updateAttributedTextIfNeeded];

    XCTAssertEqual([self renderedParagraphStyleOfLabel:label].baseWritingDirection, NSWritingDirectionRightToLeft);
}

- (void)testExplicitDirectionKeepsItsParagraphDirectionWhenTheLayoutDirectionFlips
{
    SCValdiLabel *label = [self labelWithNode:NO textDirection:@"ltr"];
    ((SCValdiLabelTextDirectionFakeViewNode *)label.valdiViewNode).isRightToLeft = YES;

    [label valdi_layoutDirectionDidChange:YES];
    [label _updateAttributedTextIfNeeded];

    NSParagraphStyle *style = [self renderedParagraphStyleOfLabel:label];
    XCTAssertEqual(style.baseWritingDirection, NSWritingDirectionLeftToRight);
    XCTAssertEqual(style.alignment, NSTextAlignmentRight);
}

#pragma mark - Rendered order

/// Index of the first character of the leftmost visual run on the first line.
static CFIndex LeftmostRunLocation(NSAttributedString *text)
{
    CTFramesetterRef framesetter = CTFramesetterCreateWithAttributedString((__bridge CFAttributedStringRef)text);
    CGPathRef path = CGPathCreateWithRect(CGRectMake(0, 0, 1000, 1000), NULL);
    CTFrameRef frame = CTFramesetterCreateFrame(framesetter, CFRangeMake(0, 0), path, NULL);
    CTLineRef line = (__bridge CTLineRef)((__bridge NSArray *)CTFrameGetLines(frame)).firstObject;
    CTRunRef run = (__bridge CTRunRef)((__bridge NSArray *)CTLineGetGlyphRuns(line)).firstObject;
    CFIndex location = CTRunGetStringRange(run).location;
    CFRelease(frame);
    CGPathRelease(path);
    CFRelease(framesetter);
    return location;
}

- (void)testBaseDirectionChangesTheVisualRunOrderOfMixedText
{
    SCValdiLabel *ltr = [self labelWithTextDirection:@"ltr" paragraphStyle:nil];
    SCValdiLabel *rtl = [self labelWithTextDirection:@"rtl" paragraphStyle:nil];

    // LTR paragraph: the Arabic name (string index 0) is the leftmost run, then the English copy.
    XCTAssertEqual(LeftmostRunLocation(ltr.attributedText), 0);
    // RTL paragraph: the English copy comes first on the left and the name sits at the right edge.
    XCTAssertGreaterThan(LeftmostRunLocation(rtl.attributedText), 0);
}

#pragma mark - Alignment follows the node direction

- (void)testLabelResolvesNaturalAlignmentFromTheNodeDirection
{
    XCTAssertEqual([SCValdiLabel valdi_resolvedAlignment:NSTextAlignmentNatural isRightToLeft:NO], NSTextAlignmentLeft);
    XCTAssertEqual([SCValdiLabel valdi_resolvedAlignment:NSTextAlignmentNatural isRightToLeft:YES], NSTextAlignmentRight);
    XCTAssertEqual([SCValdiLabel valdi_resolvedAlignment:NSTextAlignmentCenter isRightToLeft:YES], NSTextAlignmentCenter);
}

// Text inputs share SCValdiFontAttributes. Natural follows the keyboard language there, so the shared code must
// not resolve it.
- (void)testSharedAlignmentCodeLeavesNaturalAloneForTextInputs
{
    XCTAssertEqual(SCValdiFontAttributesResolveTextAlignment(NSTextAlignmentNatural, NO), NSTextAlignmentNatural);
    XCTAssertEqual(SCValdiFontAttributesResolveTextAlignment(NSTextAlignmentNatural, YES), NSTextAlignmentNatural);

    SCValdiFontAttributes *attributes = FontAttributesWithAlignment(NSTextAlignmentNatural);
    for (NSNumber *rtl in @[ @NO, @YES ]) {
        XCTAssertEqual([attributes resolveTextAlignmentWithIsRightToLeft:rtl.boolValue], NSTextAlignmentNatural);
        NSDictionary *resolved = [attributes resolveAttributesWithIsRightToLeft:rtl.boolValue traitCollection:nil];
        NSParagraphStyle *style = resolved[NSParagraphStyleAttributeName];
        XCTAssertEqual(style.alignment, NSTextAlignmentNatural, @"rtl=%@", rtl);
    }
}

- (void)testAttributedLabelWithoutTextDirectionResolvesNaturalAlignmentFromTheNode
{
    for (NSNumber *rtl in @[ @NO, @YES ]) {
        NSMutableParagraphStyle *style = [NSMutableParagraphStyle new];
        style.alignment = NSTextAlignmentNatural;
        SCValdiFontAttributes *attributes = [[SCValdiFontAttributes alloc] initWithAttributes:@{
            NSFontAttributeName : [UIFont systemFontOfSize:14],
            NSParagraphStyleAttributeName : style,
        }
                                                                                         font:nil
                                                                                        color:[UIColor blackColor]
                                                                                 textAligment:NSTextAlignmentNatural
                                                                                numberOfLines:0
                                                                                lineBreakMode:NSLineBreakByWordWrapping
                                                                         needAttributedString:YES];
        SCValdiLabel *label = [[SCValdiLabel alloc] initWithFrame:CGRectMake(0, 0, 300, 100)];
        SCValdiLabelTextDirectionFakeViewNode *node = [SCValdiLabelTextDirectionFakeViewNode new];
        node.isRightToLeft = rtl.boolValue;
        label.valdiViewNode = (id<SCValdiViewNodeProtocol>)node;
        [label valdi_setFontAttributes:attributes];
        [label valdi_setText:kRtlFirstText];
        [label _updateAttributedTextIfNeeded];

        NSParagraphStyle *rendered = [label.attributedText attribute:NSParagraphStyleAttributeName atIndex:0 effectiveRange:NULL];
        XCTAssertEqual(rendered.alignment, rtl.boolValue ? NSTextAlignmentRight : NSTextAlignmentLeft, @"rtl=%@", rtl);
        XCTAssertEqual(rendered.baseWritingDirection, NSWritingDirectionNatural, @"no textDirection, so the paragraph direction is untouched");
    }
}

- (void)testExplicitAlignmentsStillFlipInRightToLeft
{
    XCTAssertEqual(SCValdiFontAttributesResolveTextAlignment(NSTextAlignmentLeft, YES), NSTextAlignmentRight);
    XCTAssertEqual(SCValdiFontAttributesResolveTextAlignment(NSTextAlignmentRight, YES), NSTextAlignmentLeft);
    XCTAssertEqual(SCValdiFontAttributesResolveTextAlignment(NSTextAlignmentLeft, NO), NSTextAlignmentLeft);
    XCTAssertEqual(SCValdiFontAttributesResolveTextAlignment(NSTextAlignmentRight, NO), NSTextAlignmentRight);
}

- (void)testCenterAndJustifiedAreNotChanged
{
    XCTAssertEqual(SCValdiFontAttributesResolveTextAlignment(NSTextAlignmentCenter, YES), NSTextAlignmentCenter);
    XCTAssertEqual(SCValdiFontAttributesResolveTextAlignment(NSTextAlignmentJustified, YES), NSTextAlignmentJustified);
}

- (void)testPlainLabelAlignsRightInARightToLeftNode
{
    SCValdiLabel *label = [self labelWithNode:YES textDirection:nil];

    XCTAssertEqual(label.textAlignment, NSTextAlignmentRight);
}

- (void)testPlainLabelAlignsLeftInALeftToRightNode
{
    SCValdiLabel *label = [self labelWithNode:NO textDirection:nil];

    XCTAssertEqual(label.textAlignment, NSTextAlignmentLeft);
}

- (void)testAttributedLabelAlignsRightInARightToLeftNode
{
    SCValdiLabel *label = [self labelWithNode:YES textDirection:@"ltr"];

    XCTAssertEqual([self renderedParagraphStyleOfLabel:label].alignment, NSTextAlignmentRight);
}

- (void)testExplicitLeftAlignmentIsRightAlignedInRightToLeftAttributedText
{
    NSMutableParagraphStyle *style = [NSMutableParagraphStyle new];
    style.alignment = NSTextAlignmentLeft;
    SCValdiLabel *label = [self labelWithNode:YES textDirection:@"layout" paragraphStyle:style];

    XCTAssertEqual([self renderedParagraphStyleOfLabel:label].alignment, NSTextAlignmentRight);
}

- (SCValdiLabel *)labelWithNode:(BOOL)isRightToLeft textDirection:(NSString *)textDirection
{
    return [self labelWithNode:isRightToLeft textDirection:textDirection paragraphStyle:nil];
}

- (SCValdiLabel *)labelWithNode:(BOOL)isRightToLeft
                  textDirection:(NSString *)textDirection
                 paragraphStyle:(NSParagraphStyle *)paragraphStyle
{
    SCValdiLabel *label = [[SCValdiLabel alloc] initWithFrame:CGRectMake(0, 0, 300, 100)];
    SCValdiLabelTextDirectionFakeViewNode *node = [SCValdiLabelTextDirectionFakeViewNode new];
    node.isRightToLeft = isRightToLeft;
    label.valdiViewNode = (id<SCValdiViewNodeProtocol>)node;
    [label valdi_setFontAttributes:FontAttributes(paragraphStyle)];
    [label valdi_setText:kRtlFirstText];
    if (textDirection) {
        XCTAssertTrue([label valdi_setTextDirection:textDirection]);
    }
    [label _updateAttributedTextIfNeeded];
    return label;
}

#pragma mark - UIView layout direction API

- (UIView *)viewWithNodeRightToLeft:(BOOL)isRightToLeft
{
    UIView *view = [UIView new];
    SCValdiLabelTextDirectionFakeViewNode *node = [SCValdiLabelTextDirectionFakeViewNode new];
    node.isRightToLeft = isRightToLeft;
    view.valdiViewNode = (id<SCValdiViewNodeProtocol>)node;
    return view;
}

- (void)testLayoutDirectionComesFromTheViewNode
{
    XCTAssertTrue([self viewWithNodeRightToLeft:YES].valdi_isRightToLeft);
    XCTAssertFalse([self viewWithNodeRightToLeft:NO].valdi_isRightToLeft);
    XCTAssertEqual([self viewWithNodeRightToLeft:YES].valdi_layoutDirection, UIUserInterfaceLayoutDirectionRightToLeft);
}

- (void)testNativeChildrenInheritTheNearestNodeDirection
{
    UIView *container = [self viewWithNodeRightToLeft:YES];
    UIView *nativeChild = [UIView new];
    UIView *nativeGrandchild = [UIView new];
    [container addSubview:nativeChild];
    [nativeChild addSubview:nativeGrandchild];

    XCTAssertTrue(nativeChild.valdi_isRightToLeft);
    XCTAssertTrue(nativeGrandchild.valdi_isRightToLeft);
}

- (void)testNearestNodeWinsOverAnAncestorNode
{
    UIView *rtlContainer = [self viewWithNodeRightToLeft:YES];
    UIView *ltrChild = [self viewWithNodeRightToLeft:NO];
    UIView *nativeGrandchild = [UIView new];
    [rtlContainer addSubview:ltrChild];
    [ltrChild addSubview:nativeGrandchild];

    XCTAssertFalse(nativeGrandchild.valdi_isRightToLeft);
}

- (void)testViewOutsideAValdiHierarchyUsesTheUIKitDirection
{
    UIView *view = [UIView new];

    XCTAssertEqual(view.valdi_layoutDirection, view.effectiveUserInterfaceLayoutDirection);
}

#pragma mark - Scenario matrix

// Every combination of container direction, textDirection mode, text and alignment, checked against one
// oracle. System direction is covered by forcing the label's semantic content attribute, because
// UIKit's own direction must not influence the result: the node direction decides.

static NSString *const kLtrFirstText = @"Sara, محمد and 3 others";
static NSString *const kPureRtlText = @"محمد";
static NSString *const kPureLtrText = @"Sara";
static NSString *const kNeutralText = @"123 ... !?";

static NSArray<NSString *> *AllTexts(void)
{
    return @[ kRtlFirstText, kLtrFirstText, kPureRtlText, kPureLtrText, kNeutralText ];
}

// nil is "attribute never set", which must behave like "auto".
static NSArray<id> *AllModes(void)
{
    return @[ [NSNull null], @"auto", @"layout", @"ltr", @"rtl" ];
}

static NSArray<NSNumber *> *AllAlignments(void)
{
    return @[ @(NSTextAlignmentNatural), @(NSTextAlignmentLeft), @(NSTextAlignmentRight), @(NSTextAlignmentCenter),
              @(NSTextAlignmentJustified) ];
}

static NSString *ModeName(id mode)
{
    return mode == [NSNull null] ? @"unset" : mode;
}

static BOOL ModeUsesAttributedText(id mode)
{
    return mode != [NSNull null] && ![mode isEqual:@"auto"];
}

static NSWritingDirection ExpectedWritingDirection(id mode, BOOL nodeRtl)
{
    if ([mode isEqual:@"layout"]) {
        return nodeRtl ? NSWritingDirectionRightToLeft : NSWritingDirectionLeftToRight;
    }
    if ([mode isEqual:@"ltr"]) {
        return NSWritingDirectionLeftToRight;
    }
    if ([mode isEqual:@"rtl"]) {
        return NSWritingDirectionRightToLeft;
    }
    return NSWritingDirectionNatural;
}

static NSTextAlignment ExpectedAlignment(NSTextAlignment alignment, BOOL nodeRtl)
{
    switch (alignment) {
        case NSTextAlignmentNatural:
        case NSTextAlignmentLeft:
            return nodeRtl ? NSTextAlignmentRight : NSTextAlignmentLeft;
        case NSTextAlignmentRight:
            return nodeRtl ? NSTextAlignmentLeft : NSTextAlignmentRight;
        default:
            return alignment;
    }
}

static SCValdiFontAttributes *FontAttributesWithAlignment(NSTextAlignment alignment)
{
    NSMutableParagraphStyle *style = [NSMutableParagraphStyle new];
    style.alignment = alignment;
    return [[SCValdiFontAttributes alloc] initWithAttributes:@{
        NSFontAttributeName : [UIFont systemFontOfSize:14],
        NSParagraphStyleAttributeName : style,
    }
                                                        font:nil
                                                       color:[UIColor blackColor]
                                                textAligment:alignment
                                               numberOfLines:0
                                               lineBreakMode:NSLineBreakByWordWrapping
                                        needAttributedString:NO];
}

- (SCValdiLabel *)matrixLabelWithNodeRtl:(BOOL)nodeRtl
                               systemRtl:(BOOL)systemRtl
                                    mode:(id)mode
                                    text:(NSString *)text
                               alignment:(NSTextAlignment)alignment
{
    SCValdiLabel *label = [[SCValdiLabel alloc] initWithFrame:CGRectMake(0, 0, 300, 100)];
    label.semanticContentAttribute =
        systemRtl ? UISemanticContentAttributeForceRightToLeft : UISemanticContentAttributeForceLeftToRight;
    SCValdiLabelTextDirectionFakeViewNode *node = [SCValdiLabelTextDirectionFakeViewNode new];
    node.isRightToLeft = nodeRtl;
    label.valdiViewNode = (id<SCValdiViewNodeProtocol>)node;
    [label valdi_setFontAttributes:FontAttributesWithAlignment(alignment)];
    [label valdi_setText:text];
    if (mode != [NSNull null]) {
        [label valdi_setTextDirection:mode];
    }
    [label _updateAttributedTextIfNeeded];
    return label;
}

/// Returns a failure description, or nil when the label renders as the oracle expects.
- (NSString *)verifyLabel:(SCValdiLabel *)label
                  nodeRtl:(BOOL)nodeRtl
                     mode:(id)mode
                     text:(NSString *)text
                alignment:(NSTextAlignment)alignment
{
    NSTextAlignment expectedAlignment = ExpectedAlignment(alignment, nodeRtl);
    if (!ModeUsesAttributedText(mode)) {
        if (![label.text isEqualToString:text]) {
            return [NSString stringWithFormat:@"expected plain text %@, got %@", text, label.text];
        }
        if (label.textAlignment != expectedAlignment) {
            return [NSString stringWithFormat:@"plain alignment %ld, expected %ld", (long)label.textAlignment, (long)expectedAlignment];
        }
        return nil;
    }
    if (label.attributedText.length == 0) {
        return @"expected attributed text";
    }
    NSParagraphStyle *style = [label.attributedText attribute:NSParagraphStyleAttributeName atIndex:0 effectiveRange:NULL];
    NSWritingDirection expectedDirection = ExpectedWritingDirection(mode, nodeRtl);
    if (style.baseWritingDirection != expectedDirection) {
        return [NSString stringWithFormat:@"writing direction %ld, expected %ld", (long)style.baseWritingDirection, (long)expectedDirection];
    }
    if (style.alignment != expectedAlignment) {
        return [NSString stringWithFormat:@"attributed alignment %ld, expected %ld", (long)style.alignment, (long)expectedAlignment];
    }
    return nil;
}

- (void)testEveryCombinationRendersTheExpectedDirectionAndAlignment
{
    NSMutableArray<NSString *> *failures = [NSMutableArray new];
    NSUInteger total = 0;
    for (NSNumber *systemRtl in @[ @NO, @YES ]) {
        for (NSNumber *nodeRtl in @[ @NO, @YES ]) {
            for (id mode in AllModes()) {
                for (NSString *text in AllTexts()) {
                    for (NSNumber *alignment in AllAlignments()) {
                        total++;
                        SCValdiLabel *label = [self matrixLabelWithNodeRtl:nodeRtl.boolValue
                                                                 systemRtl:systemRtl.boolValue
                                                                      mode:mode
                                                                      text:text
                                                                 alignment:(NSTextAlignment)alignment.integerValue];
                        NSString *failure = [self verifyLabel:label
                                                      nodeRtl:nodeRtl.boolValue
                                                         mode:mode
                                                         text:text
                                                    alignment:(NSTextAlignment)alignment.integerValue];
                        if (failure) {
                            [failures addObject:[NSString stringWithFormat:@"system=%@ node=%@ mode=%@ align=%@ text=%@: %@",
                                                 systemRtl, nodeRtl, ModeName(mode), alignment, text, failure]];
                        }
                    }
                }
            }
        }
    }
    XCTAssertEqual(failures.count, 0U, @"%lu of %lu combinations failed:\n%@", (unsigned long)failures.count,
                   (unsigned long)total, [failures componentsJoinedByString:@"\n"]);
}

- (void)testTheResultDoesNotDependOnTheHistoryOfModesAndDirections
{
    NSMutableArray<NSString *> *failures = [NSMutableArray new];
    NSUInteger total = 0;
    for (NSNumber *fromNode in @[ @NO, @YES ]) {
        for (NSNumber *toNode in @[ @NO, @YES ]) {
            for (id fromMode in AllModes()) {
                for (id toMode in AllModes()) {
                    for (NSNumber *alignment in @[ @(NSTextAlignmentNatural), @(NSTextAlignmentLeft), @(NSTextAlignmentCenter) ]) {
                        for (NSNumber *modeFirst in @[ @NO, @YES ]) {
                            total++;
                            NSTextAlignment align = (NSTextAlignment)alignment.integerValue;
                            SCValdiLabel *label = [self matrixLabelWithNodeRtl:fromNode.boolValue
                                                                     systemRtl:NO
                                                                          mode:fromMode
                                                                          text:kRtlFirstText
                                                                     alignment:align];
                            SCValdiLabelTextDirectionFakeViewNode *node = (SCValdiLabelTextDirectionFakeViewNode *)label.valdiViewNode;
                            void (^changeMode)(void) = ^{
                                [label valdi_setTextDirection:toMode == [NSNull null] ? nil : toMode];
                            };
                            void (^flipNode)(void) = ^{
                                node.isRightToLeft = toNode.boolValue;
                                [label valdi_layoutDirectionDidChange:toNode.boolValue];
                            };
                            if (modeFirst.boolValue) {
                                changeMode();
                                flipNode();
                            } else {
                                flipNode();
                                changeMode();
                            }
                            [label _updateAttributedTextIfNeeded];

                            NSString *failure = [self verifyLabel:label nodeRtl:toNode.boolValue mode:toMode text:kRtlFirstText alignment:align];
                            if (failure) {
                                [failures addObject:[NSString stringWithFormat:@"from(node=%@ mode=%@) to(node=%@ mode=%@) align=%@ modeFirst=%@: %@",
                                                     fromNode, ModeName(fromMode), toNode, ModeName(toMode), alignment, modeFirst, failure]];
                            }
                        }
                    }
                }
            }
        }
    }
    XCTAssertEqual(failures.count, 0U, @"%lu of %lu transitions failed:\n%@", (unsigned long)failures.count,
                   (unsigned long)total, [failures componentsJoinedByString:@"\n"]);
}

- (void)testAFlipWithTheSameDirectionDoesNotReRender
{
    SCValdiLabel *label = [self matrixLabelWithNodeRtl:NO systemRtl:NO mode:@"layout" text:kRtlFirstText alignment:NSTextAlignmentNatural];
    NSAttributedString *before = label.attributedText;

    [label valdi_layoutDirectionDidChange:NO];
    [label _updateAttributedTextIfNeeded];

    XCTAssertEqualObjects(label.attributedText, before);
}

- (void)testResetReturnsToPlainRenderingFromEveryModeAndDirection
{
    NSMutableArray<NSString *> *failures = [NSMutableArray new];
    for (NSNumber *nodeRtl in @[ @NO, @YES ]) {
        for (id mode in AllModes()) {
            for (NSNumber *alignment in AllAlignments()) {
                NSTextAlignment align = (NSTextAlignment)alignment.integerValue;
                SCValdiLabel *label = [self matrixLabelWithNodeRtl:nodeRtl.boolValue systemRtl:NO mode:mode text:kRtlFirstText alignment:align];

                XCTAssertTrue([label valdi_setTextDirection:nil]);
                [label _updateAttributedTextIfNeeded];

                NSString *failure = [self verifyLabel:label nodeRtl:nodeRtl.boolValue mode:[NSNull null] text:kRtlFirstText alignment:align];
                if (failure) {
                    [failures addObject:[NSString stringWithFormat:@"node=%@ from=%@ align=%@: %@", nodeRtl, ModeName(mode), alignment, failure]];
                }
            }
        }
    }
    XCTAssertEqual(failures.count, 0U, @"%@", [failures componentsJoinedByString:@"\n"]);
}

- (void)testTheVisualRunOrderOfMixedTextFollowsTheParagraphDirection
{
    NSMutableArray<NSString *> *failures = [NSMutableArray new];
    for (NSString *text in @[ kRtlFirstText, kLtrFirstText ]) {
        for (NSNumber *nodeRtl in @[ @NO, @YES ]) {
            for (id mode in @[ @"layout", @"ltr", @"rtl" ]) {
                SCValdiLabel *label = [self matrixLabelWithNodeRtl:nodeRtl.boolValue
                                                         systemRtl:NO
                                                              mode:mode
                                                              text:text
                                                         alignment:NSTextAlignmentNatural];
                BOOL baseIsRtl = ExpectedWritingDirection(mode, nodeRtl.boolValue) == NSWritingDirectionRightToLeft;
                CFIndex leftmost = LeftmostRunLocation(label.attributedText);
                // In a left-to-right paragraph the first logical run is the leftmost one.
                BOOL ok = baseIsRtl ? leftmost > 0 : leftmost == 0;
                if (!ok) {
                    [failures addObject:[NSString stringWithFormat:@"node=%@ mode=%@ text=%@ leftmost run at %ld", nodeRtl, mode, text, (long)leftmost]];
                }
            }
        }
    }
    XCTAssertEqual(failures.count, 0U, @"%@", [failures componentsJoinedByString:@"\n"]);
}

- (void)testSemanticContentAttributeOfTheLabelNeverChangesTheOutcome
{
    NSMutableArray<NSString *> *failures = [NSMutableArray new];
    for (NSNumber *nodeRtl in @[ @NO, @YES ]) {
        for (id mode in AllModes()) {
            for (NSNumber *alignment in AllAlignments()) {
                NSTextAlignment align = (NSTextAlignment)alignment.integerValue;
                SCValdiLabel *ltrSystem = [self matrixLabelWithNodeRtl:nodeRtl.boolValue systemRtl:NO mode:mode text:kRtlFirstText alignment:align];
                SCValdiLabel *rtlSystem = [self matrixLabelWithNodeRtl:nodeRtl.boolValue systemRtl:YES mode:mode text:kRtlFirstText alignment:align];
                NSParagraphStyle *a = [ltrSystem.attributedText attribute:NSParagraphStyleAttributeName atIndex:0 effectiveRange:NULL];
                NSParagraphStyle *b = [rtlSystem.attributedText attribute:NSParagraphStyleAttributeName atIndex:0 effectiveRange:NULL];
                if (ltrSystem.textAlignment != rtlSystem.textAlignment || a.alignment != b.alignment ||
                    a.baseWritingDirection != b.baseWritingDirection) {
                    [failures addObject:[NSString stringWithFormat:@"node=%@ mode=%@ align=%@", nodeRtl, ModeName(mode), alignment]];
                }
            }
        }
    }
    XCTAssertEqual(failures.count, 0U, @"%@", [failures componentsJoinedByString:@"\n"]);
}

- (void)testNestedNodesResolveTheNearestDirectionForEveryCombination
{
    for (NSNumber *outer in @[ @NO, @YES ]) {
        for (NSNumber *middle in @[ @NO, @YES ]) {
            for (NSNumber *innerHasNode in @[ @NO, @YES ]) {
                UIView *outerView = [self viewWithNodeRightToLeft:outer.boolValue];
                UIView *middleView = [self viewWithNodeRightToLeft:middle.boolValue];
                UIView *inner = innerHasNode.boolValue ? [self viewWithNodeRightToLeft:!middle.boolValue] : [UIView new];
                UIView *nativeLeaf = [UIView new];
                [outerView addSubview:middleView];
                [middleView addSubview:inner];
                [inner addSubview:nativeLeaf];

                BOOL expectedInner = innerHasNode.boolValue ? !middle.boolValue : middle.boolValue;
                XCTAssertEqual(middleView.valdi_isRightToLeft, middle.boolValue);
                XCTAssertEqual(inner.valdi_isRightToLeft, expectedInner);
                XCTAssertEqual(nativeLeaf.valdi_isRightToLeft, expectedInner, @"outer=%@ middle=%@ innerHasNode=%@", outer, middle, innerHasNode);
            }
        }
    }
}

@end
