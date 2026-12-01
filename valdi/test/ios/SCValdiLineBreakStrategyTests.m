//
//  SCValdiLineBreakStrategyTests.m
//  Valdi
//
//  Guards the caption editor's word wrap while typing. Valdi's default paragraph style is copied from a
//  UILabel and carries NSLineBreakStrategyStandard, which includes orphan avoidance (PushOut): when the
//  last line holds a single word, the previous line's last word is pulled down, and it jumps back up as
//  soon as a second word starts. Text views that set lineBreakStrategy="none" must not do that.
//

#import "valdi/ios/Text/NSAttributedString+Valdi.h"
#import "valdi/ios/Text/SCValdiFontAttributes.h"

#import <UIKit/UIKit.h>
#import <XCTest/XCTest.h>

static const NSLineBreakStrategy kNoPushOutStrategy = NSLineBreakStrategyStandard & ~NSLineBreakStrategyPushOut;
static NSString *const kBaseSentence = @"Ok I'm gonna test a bunch of words to make it c";
static NSString *const kOneWordOnLastLine = @"Ok I'm gonna test a bunch of words to make it cl";
static NSString *const kTwoWordsOnLastLine = @"Ok I'm gonna test a bunch of words to make it clear t";

@interface SCValdiLineBreakStrategyTests : XCTestCase
@end

@implementation SCValdiLineBreakStrategyTests

- (UIFont *)_font
{
    return [UIFont fontWithName:@"Helvetica" size:17];
}

- (SCValdiFontAttributes *)_fontAttributes
{
    return [NSAttributedString fontAttributesWithCompositeValueGrowable:nil];
}

- (NSParagraphStyle *)_paragraphStyleOf:(SCValdiFontAttributes *)fontAttributes
{
    NSDictionary *attributes = [fontAttributes resolveAttributesWithIsRightToLeft:NO traitCollection:nil];
    return attributes[NSParagraphStyleAttributeName];
}

- (CGFloat)_wrapWidth
{
    return [kBaseSentence sizeWithAttributes:@{NSFontAttributeName : [self _font]}].width + 1;
}

// Lays the text out in a TextKit 1 stack configured like SCValdiTextKit1TextView (zero line fragment
// padding, word wrapping) and returns the text of every line fragment.
- (NSArray<NSString *> *)_linesForText:(NSString *)text paragraphStyle:(NSParagraphStyle *)paragraphStyle
{
    NSMutableParagraphStyle *style = [paragraphStyle mutableCopy];
    style.lineBreakMode = NSLineBreakByWordWrapping;

    NSTextStorage *textStorage = [[NSTextStorage alloc] initWithString:text
                                                            attributes:@{
                                                                NSFontAttributeName : [self _font],
                                                                NSParagraphStyleAttributeName : style,
                                                            }];
    NSLayoutManager *layoutManager = [NSLayoutManager new];
    [textStorage addLayoutManager:layoutManager];
    NSTextContainer *textContainer = [[NSTextContainer alloc] initWithSize:CGSizeMake([self _wrapWidth], CGFLOAT_MAX)];
    textContainer.lineFragmentPadding = 0;
    [layoutManager addTextContainer:textContainer];
    [layoutManager ensureLayoutForTextContainer:textContainer];

    NSMutableArray<NSString *> *lines = [NSMutableArray array];
    [layoutManager enumerateLineFragmentsForGlyphRange:NSMakeRange(0, layoutManager.numberOfGlyphs)
                                            usingBlock:^(CGRect rect,
                                                         CGRect usedRect,
                                                         NSTextContainer *container,
                                                         NSRange glyphRange,
                                                         BOOL *stop) {
        NSRange characterRange = [layoutManager characterRangeForGlyphRange:glyphRange actualGlyphRange:nil];
        [lines addObject:[text substringWithRange:characterRange]];
    }];
    return lines;
}

- (void)testLineBreakStrategyNoPushOutKeepsFirstLineStableWhileTyping
{
    SCValdiFontAttributes *fontAttributes = [[self _fontAttributes]
        fontAttributesBySettingLineBreakStrategy:[SCValdiFontAttributes lineBreakStrategyFromAttributeValue:@"noPushOut"]];
    NSParagraphStyle *style = [self _paragraphStyleOf:fontAttributes];

    NSArray<NSString *> *oneWord = [self _linesForText:kOneWordOnLastLine paragraphStyle:style];
    NSArray<NSString *> *twoWords = [self _linesForText:kTwoWordsOnLastLine paragraphStyle:style];

    XCTAssertEqual(style.lineBreakStrategy, kNoPushOutStrategy);
    XCTAssertEqualObjects(oneWord.firstObject, twoWords.firstObject, @"line 1 must not change when a second word starts on line 2. %@ vs %@", oneWord, twoWords);
    XCTAssertEqualObjects(oneWord.firstObject, @"Ok I'm gonna test a bunch of words to make it ");
}

- (void)testDefaultStyleStillUsesSystemStrategy
{
    NSParagraphStyle *style = [self _paragraphStyleOf:[self _fontAttributes]];

    XCTAssertNotEqual(style.lineBreakStrategy, kNoPushOutStrategy,
                      @"the shared default paragraph style must stay untouched so other labels keep their wrapping");
}

- (void)testSettingStrategyDoesNotMutateTheOriginalAttributes
{
    SCValdiFontAttributes *original = [self _fontAttributes];
    NSLineBreakStrategy before = [self _paragraphStyleOf:original].lineBreakStrategy;

    SCValdiFontAttributes *updated = [original fontAttributesBySettingLineBreakStrategy:kNoPushOutStrategy];

    XCTAssertNotEqual(updated, original);
    XCTAssertEqual([self _paragraphStyleOf:original].lineBreakStrategy, before);
    XCTAssertEqual([self _paragraphStyleOf:updated].lineBreakStrategy, kNoPushOutStrategy);
}

- (void)testStrategyIsWrittenOutWhenNoParagraphStyleExists
{
    SCValdiFontAttributes *withoutStyle = [[SCValdiFontAttributes alloc] initWithAttributes:@{}
                                                                                       font:nil
                                                                                      color:nil
                                                                               textAligment:NSTextAlignmentNatural
                                                                              numberOfLines:0
                                                                              lineBreakMode:NSLineBreakByWordWrapping
                                                                       needAttributedString:NO];

    SCValdiFontAttributes *updated = [withoutStyle fontAttributesBySettingLineBreakStrategy:kNoPushOutStrategy];
    NSDictionary *resolved = [updated resolveAttributesWithIsRightToLeft:NO traitCollection:nil];

    XCTAssertNotEqual(updated, withoutStyle);
    XCTAssertNotNil(resolved[NSParagraphStyleAttributeName]);
}

- (void)testAttributeValueParsing
{
    XCTAssertEqual([SCValdiFontAttributes lineBreakStrategyFromAttributeValue:@"noPushOut"], kNoPushOutStrategy);
    XCTAssertEqual([SCValdiFontAttributes lineBreakStrategyFromAttributeValue:@"none"], NSLineBreakStrategyStandard);
    XCTAssertEqual([SCValdiFontAttributes lineBreakStrategyFromAttributeValue:nil], NSLineBreakStrategyStandard);
    XCTAssertEqual([SCValdiFontAttributes lineBreakStrategyFromAttributeValue:@"other"], NSLineBreakStrategyStandard);
}

@end
