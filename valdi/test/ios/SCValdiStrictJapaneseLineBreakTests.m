//
//  SCValdiStrictJapaneseLineBreakTests.m
//  valdi-ios
//
//  Japanese text must not wrap so that a line starts with a small kana or the prolonged sound
//  mark (e.g. "オプトアウトのチ" / "ェックボックス"). TextKit only applies those kinsoku rules
//  when the text carries the strict line-break language tag.
//

#import <CoreText/CoreText.h>
#import <XCTest/XCTest.h>

#import "valdi/ios/Text/NSAttributedString+Valdi.h"
#import "valdi/ios/Text/SCValdiFontAttributes.h"
#import "valdi/ios/Text/SCValdiTextLayout.h"
#import "valdi/ios/Views/SCValdiLabel.h"
#import "valdi/ios/Views/SCValdiTextView.h"

@interface SCValdiLabel (StrictJapaneseLineBreakTests)
- (void)valdi_setText:(id)textValue;
- (void)valdi_setFontAttributes:(SCValdiFontAttributes *)fontAttributes;
@end

@interface SCValdiTextView (StrictJapaneseLineBreakTests)
- (BOOL)_updateAttributedTextIfNeeded;
- (void)valdi_setValue:(id)textValue;
@end

static NSString *const kJapaneseText = @"国の法律または EU 法に違反するコンテンツを報告する場合は、"
                                       @"オプトアウトのチェックボックスを選択してください。"
                                       @"ユーザーをブロックすると、そのユーザーはあなたのストーリーを閲覧できなくなります。";

@interface SCValdiStrictJapaneseLineBreakTests : XCTestCase
@end

@implementation SCValdiStrictJapaneseLineBreakTests {
    BOOL _previousStrictJapaneseLineBreakingEnabled;
}

- (void)setUp
{
    [super setUp];
    _previousStrictJapaneseLineBreakingEnabled = [SCValdiFontAttributes strictJapaneseLineBreakingEnabled];
}

- (void)tearDown
{
    [SCValdiFontAttributes setStrictJapaneseLineBreakingEnabled:_previousStrictJapaneseLineBreakingEnabled];
    [super tearDown];
}

static SCValdiFontAttributes *JapaneseFontAttributes(void)
{
    // Matches the reported DSA report form label.
    UIFont *font = [UIFont fontWithName:@"AvenirNext-Regular" size:12];
    return [[SCValdiFontAttributes alloc] initWithAttributes:@{NSFontAttributeName : font}
                                                        font:nil
                                                       color:[UIColor blackColor]
                                                textAligment:NSTextAlignmentNatural
                                               numberOfLines:0
                                               lineBreakMode:NSLineBreakByWordWrapping
                                        needAttributedString:NO];
}

/// Widths at which some line starts with a character Japanese strict line breaking forbids there.
/// Uses CoreText, which UILabel and NSStringDrawing (the measurement path) lay out with.
static NSArray<NSNumber *> *WidthsWithForbiddenLineStarts(NSAttributedString *text)
{
    NSCharacterSet *forbiddenLineStarts = [NSCharacterSet characterSetWithCharactersInString:@"ァィゥェォッャュョヮーぁぃぅぇぉっゃゅょゎ"];
    CTFramesetterRef framesetter = CTFramesetterCreateWithAttributedString((__bridge CFAttributedStringRef)text);
    NSMutableArray<NSNumber *> *widths = [NSMutableArray new];
    for (CGFloat width = 60; width <= 420; width += 1) {
        CGPathRef path = CGPathCreateWithRect(CGRectMake(0, 0, width, 10000), NULL);
        CTFrameRef frame = CTFramesetterCreateFrame(framesetter, CFRangeMake(0, 0), path, NULL);
        NSArray *lines = (__bridge NSArray *)CTFrameGetLines(frame);
        for (id line in lines) {
            CFRange range = CTLineGetStringRange((__bridge CTLineRef)line);
            if (range.location > 0 && [forbiddenLineStarts characterIsMember:[text.string characterAtIndex:range.location]]) {
                [widths addObject:@(width)];
                break;
            }
        }
        CFRelease(frame);
        CGPathRelease(path);
    }
    CFRelease(framesetter);
    return widths;
}

- (NSAttributedString *)resolvedTextWithStrictLineBreaking:(BOOL)enabled
{
    [SCValdiFontAttributes setStrictJapaneseLineBreakingEnabled:enabled];
    NSDictionary *attributes = [JapaneseFontAttributes() resolveAttributesWithIsRightToLeft:NO traitCollection:nil];
    return [[NSAttributedString alloc] initWithString:kJapaneseText attributes:attributes];
}

- (void)testResolvedAttributesCarryStrictLanguageOnlyWhenEnabled
{
    NSAttributedString *strict = [self resolvedTextWithStrictLineBreaking:YES];
    XCTAssertEqualObjects([strict attribute:NSLanguageIdentifierAttributeName atIndex:0 effectiveRange:NULL],
                          SCValdiStrictJapaneseLanguageIdentifier);

    NSAttributedString *loose = [self resolvedTextWithStrictLineBreaking:NO];
    XCTAssertNil([loose attribute:NSLanguageIdentifierAttributeName atIndex:0 effectiveRange:NULL]);
}

- (void)testStrictLineBreakingKeepsSmallKanaAndProlongedSoundMarkOffLineStarts
{
    // Guards that the sweep can detect the defect at all. Untagged text follows the process
    // locale, so tag the baseline "ja" to get the default Japanese rules a Japanese device uses,
    // which do start lines with these characters at some widths.
    NSMutableAttributedString *japaneseDefault = [[self resolvedTextWithStrictLineBreaking:NO] mutableCopy];
    [japaneseDefault addAttribute:NSLanguageIdentifierAttributeName value:@"ja" range:NSMakeRange(0, japaneseDefault.length)];
    XCTAssertGreaterThan(WidthsWithForbiddenLineStarts(japaneseDefault).count, 0U);

    NSArray<NSNumber *> *widths = WidthsWithForbiddenLineStarts([self resolvedTextWithStrictLineBreaking:YES]);
    XCTAssertEqual(widths.count, 0U, @"lines start with small kana or ー at widths %@", widths);
}

- (void)testMeasuredHeightMatchesRenderedLayoutWithStrictLineBreaking
{
    [SCValdiFontAttributes setStrictJapaneseLineBreakingEnabled:YES];
    SCValdiFontAttributes *fontAttributes = JapaneseFontAttributes();
    UITraitCollection *traits = [UITraitCollection traitCollectionWithDisplayScale:3.0];
    NSDictionary *attributes = [fontAttributes resolveAttributesWithIsRightToLeft:NO traitCollection:traits];
    NSAttributedString *text = [[NSAttributedString alloc] initWithString:kJapaneseText attributes:attributes];

    UILabel *label = [[UILabel alloc] init];
    label.numberOfLines = 0;
    label.attributedText = text;
    for (CGFloat width = 60; width <= 420; width += 7) {
        CGSize measured = [SCValdiTextLayout measureSizeWithMaxSize:CGSizeMake(width, CGFLOAT_MAX)
                                                      fontAttributes:fontAttributes
                                                         fontManager:nil
                                                                text:kJapaneseText
                                                     traitCollection:traits];
        CGFloat renderedHeight = [label sizeThatFits:CGSizeMake(width, CGFLOAT_MAX)].height;
        XCTAssertEqualWithAccuracy(measured.height, renderedHeight, 1.0,
                                   @"at width %.0f measurement (%.2f) disagrees with UILabel (%.2f)",
                                   width, measured.height, renderedHeight);
    }
}

- (void)testLabelRendersPlainStringWithStrictLanguage
{
    [SCValdiFontAttributes setStrictJapaneseLineBreakingEnabled:YES];
    SCValdiLabel *label = [[SCValdiLabel alloc] initWithFrame:CGRectMake(0, 0, 240, 200)];
    [label valdi_setFontAttributes:JapaneseFontAttributes()];
    [label valdi_setText:kJapaneseText];
    [label sizeThatFits:label.bounds.size];
    [label layoutIfNeeded];

    XCTAssertEqualObjects(label.attributedText.string, kJapaneseText);
    XCTAssertEqualObjects([label.attributedText attribute:NSLanguageIdentifierAttributeName atIndex:0 effectiveRange:NULL],
                          SCValdiStrictJapaneseLanguageIdentifier);
}

- (void)testLabelKeepsPlainTextPathWhenDisabled
{
    [SCValdiFontAttributes setStrictJapaneseLineBreakingEnabled:NO];
    SCValdiLabel *label = [[SCValdiLabel alloc] initWithFrame:CGRectMake(0, 0, 240, 200)];
    [label valdi_setFontAttributes:JapaneseFontAttributes()];
    [label valdi_setText:kJapaneseText];
    [label sizeThatFits:label.bounds.size];
    [label layoutIfNeeded];

    XCTAssertEqualObjects(label.text, kJapaneseText);
    XCTAssertNil([label.attributedText attribute:NSLanguageIdentifierAttributeName atIndex:0 effectiveRange:NULL]);
}

- (void)testPlainTextViewTagsTextAndTypingAttributes
{
    [SCValdiFontAttributes setStrictJapaneseLineBreakingEnabled:YES];
    SCValdiTextView *view = [[SCValdiTextView alloc] initWithFrame:CGRectMake(0, 0, 240, 200)];
    [view valdi_setValue:kJapaneseText];
    [view setNeedsLayout];
    [view layoutIfNeeded];

    UITextView *textView = nil;
    for (UIView *subview in view.subviews) {
        if ([subview isKindOfClass:UITextView.class] && ((UITextView *)subview).editable) {
            textView = (UITextView *)subview;
            break;
        }
    }
    XCTAssertNotNil(textView);
    XCTAssertEqualObjects(textView.text, kJapaneseText);

    NSRange effectiveRange;
    XCTAssertEqualObjects([textView.textStorage attribute:NSLanguageIdentifierAttributeName
                                                  atIndex:0
                                    longestEffectiveRange:&effectiveRange
                                                  inRange:NSMakeRange(0, textView.textStorage.length)],
                          SCValdiStrictJapaneseLanguageIdentifier);
    XCTAssertEqual(effectiveRange.length, kJapaneseText.length);
    XCTAssertEqualObjects(textView.typingAttributes[NSLanguageIdentifierAttributeName],
                          SCValdiStrictJapaneseLanguageIdentifier);
}

@end
