//
//  SCValdiLabel.m
//  Valdi
//
//  Created by Simon Corsin on 5/18/20.
//

#import "valdi/ios/Views/SCValdiLabel.h"
#import "valdi/ios/Views/SCValdiTextLayoutView.h"
#import "valdi_core/SCValdiLogger.h"
#import "valdi_core/UIColor+Valdi.h"
#import "valdi/ios/Categories/UIView+Valdi.h"

#import "valdi/ios/Text/NSAttributedString+Valdi.h"
#import "valdi/ios/Text/SCValdiFontAttributes.h"
#import "valdi/ios/Text/SCValdiFont.h"
#import "valdi/ios/Text/SCValdiAttributedText.h"
#import "valdi/ios/Text/SCValdiCustomUnderlineStyle.h"
#import "valdi/ios/Text/SCValdiInlineTextChildLayout.h"
#import "valdi/ios/Text/SCValdiTextLayout.h"
#import "valdi/ios/Text/SCValdiTextGradientHelper.h"
#import "valdi/ios/Text/SCValdiProcessedText.h"
#import "valdi/ios/Gestures/SCValdiGestureRecognizers.h"

#import "valdi_core/SCValdiContentViewProviding.h"
#import "valdi_core/SCMacros.h"
#import "valdi_core/SCValdiRectUtils.h"
#import "valdi_core/SCValdiResult.h"

static NSString *const kTextGradientLayoutKey = @"text_gradient";

@interface SCValdiLabel() <SCValdiContentViewProviding, SCValdiTextLayoutViewDelegate>

- (void)updateLabelMode:(SCValdiTextMode)labelMode;
- (void)updateLabelMode:(SCValdiTextMode)labelMode usesEffectsLayoutManager:(BOOL)usesEffectsLayoutManager;
- (SCValdiTextLayoutView *)_ensureTextLayoutViewWithUsesEffectsLayoutManager:(BOOL)usesEffectsLayoutManager;
- (void)_applySelectionStateToTextLayoutView;
- (void)_setNeedsAttributedTextUpdateForPendingSelectableTextLayoutViewIfNeeded;
- (void)_updateInlineTextAttachmentsIfNeeded;
- (void)_updateInlineTextChildFrames;
- (void)_updateInlineTextChildAnimations;

- (void)updateLabelMode:(SCValdiTextMode)labelMode;
- (void)updateLabelMode:(SCValdiTextMode)labelMode usesEffectsLayoutManager:(BOOL)usesEffectsLayoutManager;

@end

@implementation SCValdiLabel {
    SCValdiTextLayoutView *_textLayoutView;
    UIView *_valdiChildrenContainerView;
    SCValdiFontAttributes *_fontAttributes;
    id<SCValdiFontManagerProtocol> _fontManager;
    id _textValue;
    BOOL _needAttributedTextUpdate;
    SCValdiTextMode _labelMode;
    BOOL _hasOnTapGestureRecognizer;
    SCValdiTextGradientHelper *_textGradientHelper;
    SCValdiProcessedText *_processedText;
    BOOL _updateOnLayout;
    SCValdiCustomUnderlineStyle *_customUnderlineStyle;
    NSString *_textDirection;
    BOOL _lastIsRightToLeft;
    BOOL _selectable;
    NSArray *_selection;
    id<SCValdiFunction> _onSelectionChange;
    id<SCValdiFunction> _onTextSelectionMenu;
    id<SCValdiFunction> _onTextSelectionMenuAction;
    BOOL _loggedMissingFontAttributes;
}

+ (BOOL)valdi_managesChildFrames
{
    return YES;
}

- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];

    if (self) {
        self.shadowOffset = CGSizeMake(0, 0);
        self.userInteractionEnabled = YES;
        self.adjustsFontForContentSizeCategory = NO;
        _labelMode = SCValdiTextModeText;
    }

    return self;
}

- (void)dealloc
{
    [_textLayoutView stopAnimations];
}

- (void)valdi_applySlowClipping:(BOOL)slowClipping animator:(id<SCValdiAnimatorProtocol> )animator
{
    self.clipsToBounds = slowClipping;
}

- (void)layoutSubviews
{
    [self _updateTextGradientColorIfNeeded];
    [self _updateAttributedTextIfNeeded];
    [self _updateInlineTextAttachmentsIfNeeded];
    [super layoutSubviews];
    _textLayoutView.frame = self.bounds;
    _valdiChildrenContainerView.frame = self.bounds;
    [_textLayoutView layoutIfNeeded];
    [self _updateInlineTextChildFrames];
    [self _updateInlineTextChildAnimations];

    // TODO(3065): Also update on view size changed
    if (_updateOnLayout) {
        // Everything has been layed out, Attributed text callbacks go here
        [_textLayoutView performOnLayoutCallbacks];
        _updateOnLayout = NO;
    }
}

- (CGPoint)convertPoint:(CGPoint)point fromView:(UIView *)view
{
    return [self valdi_convertPoint:point fromView:view];
}

- (CGPoint)convertPoint:(CGPoint)point toView:(UIView *)view
{
    return [self valdi_convertPoint:point toView:view];
}

- (CGSize)sizeThatFits:(CGSize)size
{
    [self _updateAttributedTextIfNeeded];
    return [super sizeThatFits:size];
}

- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event
{
    if (self.valdiHitTest != nil) {
        return [self valdi_hitTest:point withEvent:event withCustomHitTest:self.valdiHitTest];
    }
    return [super hitTest:point withEvent:event];
}

- (BOOL)pointInside:(CGPoint)point withEvent:(UIEvent *)event
{
    return [super pointInside:point withEvent:event];
}

+ (CGSize)measureSizeWithMaxSize:(CGSize)maxSize
                  fontAttributes:(SCValdiFontAttributes *)fontAttributes
                     fontManager:(id<SCValdiFontManagerProtocol>)fontManager
                            text:(id)text
                 traitCollection:(UITraitCollection *)traitCollection
{
    return [SCValdiTextLayout measureSizeWithMaxSize:maxSize
                                      fontAttributes:fontAttributes
                                         fontManager:fontManager
                                                text:text
                                     traitCollection:traitCollection];
}

- (BOOL)_needAttributedString
{
    // Plain UILabel text has no paragraph style to carry the base writing direction.
    if (_textDirection != nil) {
        return YES;
    }

    // Plain UILabel text cannot carry the language attribute that selects strict line breaking.
    if (_fontAttributes.needAttributedString || [SCValdiFontAttributes strictJapaneseLineBreakingEnabled]) {
        return YES;
    }

    if (_textValue && (![_textValue isKindOfClass:[NSString class]])) {
        return YES;
    }

    return NO;
}

- (BOOL)_isSelectable
{
    return _selectable;
}

- (void)_updateInlineTextAttachmentsIfNeeded
{
    if (_labelMode != SCValdiTextModeValdiTextLayout || _textLayoutView == nil) {
        return;
    }
    if (!_processedText.hasInlineViewAttachment) {
        return;
    }
    [_textLayoutView updateInlineAttachmentsAndUpdate];
}

- (void)_updateInlineTextChildFrames
{
    if (_labelMode != SCValdiTextModeValdiTextLayout || _textLayoutView == nil) {
        return;
    }
    UIView *childrenContainerView = _valdiChildrenContainerView;
    if (childrenContainerView == nil) {
        return;
    }
    SCValdiTextLayout *textLayout = _textLayoutView.textLayout;
    CGRect usedRect = textLayout.usedRect;
    CGPoint drawOrigin = CGPointMake(self.bounds.origin.x - usedRect.origin.x,
                                     self.bounds.origin.y + (textLayout.size.height - usedRect.size.height) / 2.0 -
                                         usedRect.origin.y);
    SCValdiApplyInlineTextChildFrames(_processedText,
                                      textLayout.layoutManager,
                                      textLayout.textContainer,
                                      drawOrigin,
                                      childrenContainerView);
}

- (void)_updateInlineTextChildAnimations
{
    if (_labelMode != SCValdiTextModeValdiTextLayout || _textLayoutView == nil) {
        return;
    }
    UIView *childrenContainerView = _valdiChildrenContainerView;
    if (childrenContainerView == nil) {
        return;
    }
    SCValdiTextLayoutView *textLayoutView = _textLayoutView;
    SCValdiApplyInlineTextChildAnimations(_processedText,
                                          childrenContainerView,
                                          ^SCValdiTextAnimationPresentation *(NSRange range) {
                                              return [textLayoutView animatedTextPresentationForRange:range];
                                          });
}

#pragma mark - SCValdiContentViewProviding

- (UIView *)contentViewForInsertingValdiChildren
{
    if (_valdiChildrenContainerView == nil) {
        _valdiChildrenContainerView = [[UIView alloc] initWithFrame:self.bounds];
        _valdiChildrenContainerView.backgroundColor = [UIColor clearColor];
        _valdiChildrenContainerView.isAccessibilityElement = NO;
        if (_textLayoutView.superview == self) {
            [self insertSubview:_valdiChildrenContainerView aboveSubview:_textLayoutView];
        } else {
            [self addSubview:_valdiChildrenContainerView];
        }
    }
    return _valdiChildrenContainerView;
}

- (void)valdi_setSelectable:(BOOL)selectable
{
    if (_selectable == selectable) {
        return;
    }

    _selectable = selectable;
    [_textLayoutView setSelectable:selectable];
    _needAttributedTextUpdate = YES;
    [self setNeedsLayout];
}

- (BOOL)valdi_setSelection:(NSArray *)selection
{
    if (selection.count != 2) {
        if (selection.count != 0) {
            SCLogValdiError(@"Setting text selection requires a start and end point");
            return NO;
        }
        _selection = nil;
        if (_textLayoutView) {
            return [_textLayoutView setSelection:@[@0, @0]];
        }
        return YES;
    }
    if (![selection[0] isKindOfClass:[NSNumber class]] || ![selection[1] isKindOfClass:[NSNumber class]]) {
        SCLogValdiError(@"Setting text selection requires number start and end points");
        return NO;
    }

    _selection = [selection copy];
    if (_textLayoutView) {
        return [_textLayoutView setSelection:_selection];
    }
    if (_selectable) {
        _needAttributedTextUpdate = YES;
        [self setNeedsLayout];
    }
    return YES;
}

- (void)valdi_setOnSelectionChange:(id<SCValdiFunction>)onSelectionChange
{
    _onSelectionChange = onSelectionChange;
    [_textLayoutView setOnSelectionChange:onSelectionChange];
    [self _setNeedsAttributedTextUpdateForPendingSelectableTextLayoutViewIfNeeded];
}

- (void)valdi_setOnTextSelectionMenu:(id<SCValdiFunction>)onTextSelectionMenu
{
    _onTextSelectionMenu = onTextSelectionMenu;
    [_textLayoutView setOnTextSelectionMenu:onTextSelectionMenu];
    [self _setNeedsAttributedTextUpdateForPendingSelectableTextLayoutViewIfNeeded];
}

- (void)valdi_setOnTextSelectionMenuAction:(id<SCValdiFunction>)onTextSelectionMenuAction
{
    _onTextSelectionMenuAction = onTextSelectionMenuAction;
    [_textLayoutView setOnTextSelectionMenuAction:onTextSelectionMenuAction];
    [self _setNeedsAttributedTextUpdateForPendingSelectableTextLayoutViewIfNeeded];
}

- (SCValdiAttributedTextOnTapGestureRecognizer *)_getAttributedTextOnTapGestureRecognizer
{
    if (!_hasOnTapGestureRecognizer) {
        return nil;
    }

    for (UIGestureRecognizer *gestureRecognizer in self.gestureRecognizers) {
        SCValdiAttributedTextOnTapGestureRecognizer *attributedOnTapGestureRecognizer = ObjectAs(gestureRecognizer, SCValdiAttributedTextOnTapGestureRecognizer);
        if (attributedOnTapGestureRecognizer) {
            return attributedOnTapGestureRecognizer;
        }
    }

    return nil;
}

- (void)_removeAttributedTextOnTapGestureRecognizer
{
    SCValdiAttributedTextOnTapGestureRecognizer *attributedOnTapGestureRecognizer = [self _getAttributedTextOnTapGestureRecognizer];
    if (attributedOnTapGestureRecognizer) {
        _hasOnTapGestureRecognizer = NO;
        [self removeGestureRecognizer:attributedOnTapGestureRecognizer];
    }
}

- (void)_addAttributedTextOnTapGestureRecognizer
{
    SCValdiAttributedTextOnTapGestureRecognizer *attributedOnTapGestureRecognizer = [self _getAttributedTextOnTapGestureRecognizer];
    if (!attributedOnTapGestureRecognizer) {
        attributedOnTapGestureRecognizer = [[SCValdiAttributedTextOnTapGestureRecognizer alloc] init];
        _hasOnTapGestureRecognizer = YES;
        [self addGestureRecognizer:attributedOnTapGestureRecognizer];
    }
    attributedOnTapGestureRecognizer.functionProvider = _textLayoutView;
}

- (void)_updateAttributedTextIfNeeded
{
    if (_needAttributedTextUpdate) {
        _needAttributedTextUpdate = NO;

        BOOL isRightToLeft = self.valdiViewNode.isRightToLeft;
        _lastIsRightToLeft = isRightToLeft;
        UITraitCollection *traitCollection = self.valdiContext.traitCollection;

        SCValdiFontAttributes *fontAttributes = [self fontAttributes];

        if (_fontAttributes == nil && _textValue != nil && ![_textValue isKindOfClass:[NSString class]] &&
            !_loggedMissingFontAttributes) {
            _loggedMissingFontAttributes = YES;
            SCLogValdiError(@"SCValdiLabel rendering text without applied fontSpecs (text class: %@, frame: %@)",
                            [_textValue class], NSStringFromCGRect(self.frame));
        }

        if ([self _needAttributedString] || [self _isSelectable]) {
            UIColor *textGradientColor = _textGradientHelper.gradientColor;
            SCValdiProcessedTextConfiguration *configuration = nil;
            if (textGradientColor != nil || _customUnderlineStyle != nil) {
                configuration = [SCValdiProcessedTextConfiguration new];
                configuration.foregroundColorOverride = textGradientColor;
                if (_customUnderlineStyle != nil) {
                    configuration.customUnderlineStyle = _customUnderlineStyle;
                    configuration.customUnderlineMode = SCValdiProcessedTextCustomUnderlineModeRemoveNativeUnderline;
                }
            }

            _processedText =
                [SCValdiProcessedText processedTextWithAttributeValue:_textValue
                                                           attributes:[self _resolvedTextAttributesWithFontAttributes:fontAttributes
                                                                                                        isRightToLeft:isRightToLeft
                                                                                                      traitCollection:traitCollection]
                                                        isRightToLeft:isRightToLeft
                                                          fontManager:_fontManager
                                                      traitCollection:traitCollection
                                                        configuration:configuration];
            NSAttributedString *displayAttributedString = _processedText.attributedString;

            BOOL hasOnTap = _processedText.hasOnTap;
            BOOL hasOnLayout = _processedText.hasOnLayout;
            BOOL hasAnimationTransform = _processedText.hasAnimationTransform;
            BOOL hasInlineViewAttachment = _processedText.hasInlineViewAttachment;
            BOOL hasCustomUnderlineAttribute = _processedText.hasCustomUnderline;
            BOOL hasOuterOutline = _processedText.hasOuterOutline;
            // Mirrors SCValdiTextView's needsEffectsLayoutManager: animation transform, outer outline,
            // or custom underline. Omitting the latter two meant outline-only text fell through to
            // SCValdiTextModeAttributedText, where UILabel ignores kSCValdiOuterOutlineWidthAttribute
            // entirely, and static custom-underline text got usesEffectsLayoutManager:NO, which skips
            // drawing kSCValdiTextViewCustomUnderlineColorAttribute.
            BOOL needsEffectsLayoutManager = hasAnimationTransform || hasOuterOutline || hasCustomUnderlineAttribute;
            if ([self _isSelectable] || hasOnTap || hasOnLayout || hasCustomUnderlineAttribute ||
                hasAnimationTransform || hasInlineViewAttachment || hasOuterOutline) {
                [self updateLabelMode:SCValdiTextModeValdiTextLayout
              usesEffectsLayoutManager:needsEffectsLayoutManager];
                [_textLayoutView setCustomUnderlineStyle:_customUnderlineStyle
                                  sourceAttributedString:_processedText.customUnderlineSourceString
                                         characterRanges:_processedText.customUnderlineCharacterRanges];
                _textLayoutView.maxNumberOfLines = fontAttributes.numberOfLines;
                [_textLayoutView setProcessedText:_processedText];
                [self _applySelectionStateToTextLayoutView];
                if (hasAnimationTransform) {
                    [_textLayoutView invalidateAnimatedTextProgress];
                } else {
                    [_textLayoutView stopAnimations];
                }
            } else {
                [self updateLabelMode:SCValdiTextModeAttributedText];
                [_textLayoutView stopAnimations];

                self.attributedText = displayAttributedString;
            }

            if (hasOnLayout) {
                _updateOnLayout = YES;
            }

            if (hasOnTap) {
                [self _addAttributedTextOnTapGestureRecognizer];
            } else {
                [self _removeAttributedTextOnTapGestureRecognizer];
            }

        } else {
            // Can set without attributed text

            _processedText = nil;
            [self updateLabelMode:SCValdiTextModeText];
            [_textLayoutView stopAnimations];
            [self _removeAttributedTextOnTapGestureRecognizer];

            UIFont *font = [fontAttributes.font resolveFontFromTraitCollection:traitCollection];
            if (self.font != font) {
                self.font = font;
            }

            if (self.textColor != fontAttributes.color) {
                self.textColor = fontAttributes.color;
            }

            NSTextAlignment resolvedTextAlignment =
                [SCValdiLabel valdi_resolvedAlignment:[fontAttributes resolveTextAlignmentWithIsRightToLeft:isRightToLeft]
                                        isRightToLeft:isRightToLeft];
            if (self.textAlignment != resolvedTextAlignment) {
                self.textAlignment = resolvedTextAlignment;
            }

            self.text = _textValue;
        }

        // Overrides color for attributed and non-attributed text if text gradient is specified
        UIColor *textGradientColor = _textGradientHelper.gradientColor;
        if (textGradientColor && self.textColor != textGradientColor) {
            self.textColor = textGradientColor;
        }

        if (self.numberOfLines != fontAttributes.numberOfLines) {
            self.numberOfLines = fontAttributes.numberOfLines;
        }
        if (_textLayoutView) {
            _textLayoutView.maxNumberOfLines = fontAttributes.numberOfLines;
            _textLayoutView.defaultTextColor = self.textColor;
        }

        // When rendering, we always set the label's lineBreakMode to lineBreakByTruncatingTail, even when the attributed text
        // has a different line break mode. This ensures the label still tries to fill out all available space
        // with text (if numberOfLines allows) and if the text doesn't fit - it renders a nice ellipsis at the end of the last visible line.
        if (fontAttributes.lineBreakMode == NSLineBreakByClipping) {
            self.lineBreakMode = NSLineBreakByClipping;
        } else {
            self.lineBreakMode = NSLineBreakByTruncatingTail;
        }

    }
}

- (BOOL)requiresLayoutWhenAnimatingBounds
{
    return NO;
}

- (SCValdiFontAttributes *)fontAttributes
{
    if (_fontAttributes) {
        return _fontAttributes;
    }
    return [NSAttributedString defaultFontAttributes];
}

- (void)valdi_setFontManager:(id<SCValdiFontManagerProtocol>)fontManager
{
    _fontManager = fontManager;
}

- (void)valdi_setFontAttributes:(SCValdiFontAttributes *)fontAttributes
{
    _fontAttributes = fontAttributes;
    if (fontAttributes != nil) {
        _loggedMissingFontAttributes = NO;
    }
    _needAttributedTextUpdate = YES;
    [self setNeedsLayout];
}

- (void)valdi_setText:(id)textValue
{
    _textValue = textValue;
    _needAttributedTextUpdate = YES;
    [self setNeedsLayout];
}

+ (NSWritingDirection)valdi_writingDirectionForTextDirection:(NSString *)textDirection isRightToLeft:(BOOL)isRightToLeft
{
    if ([textDirection isEqualToString:@"ltr"]) {
        return NSWritingDirectionLeftToRight;
    }
    if ([textDirection isEqualToString:@"rtl"]) {
        return NSWritingDirectionRightToLeft;
    }
    if ([textDirection isEqualToString:@"layout"]) {
        return isRightToLeft ? NSWritingDirectionRightToLeft : NSWritingDirectionLeftToRight;
    }
    return NSWritingDirectionNatural;
}

/// UIKit resolves NSTextAlignmentNatural from the system locale, which ignores a `direction` set on a container.
/// Labels resolve it from the node direction instead. Text inputs keep Natural on purpose, because it follows the
/// keyboard language there, so this is not part of SCValdiFontAttributes.
+ (NSTextAlignment)valdi_resolvedAlignment:(NSTextAlignment)alignment isRightToLeft:(BOOL)isRightToLeft
{
    if (alignment == NSTextAlignmentNatural) {
        return isRightToLeft ? NSTextAlignmentRight : NSTextAlignmentLeft;
    }
    return alignment;
}

- (NSDictionary<NSAttributedStringKey, id> *)_resolvedTextAttributesWithFontAttributes:(SCValdiFontAttributes *)fontAttributes
                                                                         isRightToLeft:(BOOL)isRightToLeft
                                                                       traitCollection:(UITraitCollection *)traitCollection
{
    NSDictionary<NSAttributedStringKey, id> *attributes = [fontAttributes resolveAttributesWithIsRightToLeft:isRightToLeft
                                                                                              traitCollection:traitCollection];
    NSParagraphStyle *existingStyle = ObjectAs(attributes[NSParagraphStyleAttributeName], NSParagraphStyle);
    BOOL needsNaturalAlignmentResolved = existingStyle != nil && existingStyle.alignment == NSTextAlignmentNatural;
    if (_textDirection == nil && !needsNaturalAlignmentResolved) {
        return attributes;
    }

    NSMutableDictionary<NSAttributedStringKey, id> *resolved = [attributes mutableCopy] ?: [NSMutableDictionary new];
    NSMutableParagraphStyle *paragraphStyle = [existingStyle mutableCopy];
    if (paragraphStyle == nil) {
        paragraphStyle = [NSMutableParagraphStyle new];
        paragraphStyle.alignment = [SCValdiLabel valdi_resolvedAlignment:[fontAttributes resolveTextAlignmentWithIsRightToLeft:isRightToLeft]
                                                           isRightToLeft:isRightToLeft];
    } else {
        paragraphStyle.alignment = [SCValdiLabel valdi_resolvedAlignment:paragraphStyle.alignment isRightToLeft:isRightToLeft];
    }
    if (_textDirection != nil) {
        paragraphStyle.baseWritingDirection = [SCValdiLabel valdi_writingDirectionForTextDirection:_textDirection
                                                                                     isRightToLeft:isRightToLeft];
    }
    resolved[NSParagraphStyleAttributeName] = [paragraphStyle copy];
    return [resolved copy];
}

- (void)valdi_layoutDirectionDidChange:(BOOL)isRightToLeft
{
    if (_lastIsRightToLeft == isRightToLeft) {
        return;
    }
    _lastIsRightToLeft = isRightToLeft;
    // Alignment resolves from the node direction in every mode, not only "layout".
    _needAttributedTextUpdate = YES;
    [self setNeedsLayout];
}

- (BOOL)valdi_setTextDirection:(NSString *)textDirection
{
    if (textDirection != nil && ![@[ @"auto", @"layout", @"ltr", @"rtl" ] containsObject:textDirection]) {
        return NO;
    }
    NSString *resolved = [textDirection isEqualToString:@"auto"] ? nil : textDirection;
    if ((_textDirection == nil && resolved == nil) || [_textDirection isEqualToString:resolved]) {
        return YES;
    }
    _textDirection = [resolved copy];
    _needAttributedTextUpdate = YES;
    [self setNeedsLayout];
    return YES;
}

- (void)valdi_setCustomUnderlineStyle:(SCValdiCustomUnderlineStyle *)customUnderlineStyle
{
    _customUnderlineStyle = customUnderlineStyle;
    _needAttributedTextUpdate = YES;
    [self setNeedsLayout];
}

- (SCValdiTextGradientHelper *)_createTextGradientHelperIfNeeded
{
    if (!_textGradientHelper) {
        _textGradientHelper = [SCValdiTextGradientHelper new];
    }
    return _textGradientHelper;
}

- (BOOL)valdi_setTextGradient:(NSArray *)attributeValue
                        animator:(id<SCValdiAnimatorProtocol>)animator
{
    NSArray *colors = attributeValue.firstObject;
    if (colors.count < 2) {
        if (_textGradientHelper) {
            [_textGradientHelper setGradientAttributes:nil];
        }
        [self.valdiViewNode setDidFinishLayoutBlock:nil forKey:kTextGradientLayoutKey];
        _needAttributedTextUpdate = YES;
        [self setNeedsLayout];
        return YES;
    }

    [[self _createTextGradientHelperIfNeeded] setGradientAttributes:attributeValue];
    _needAttributedTextUpdate = YES;
    [self setNeedsLayout];
    [self _updateTextGradientLayerWithAnimator:animator];

    [self.valdiViewNode setDidFinishLayoutBlock:^(SCValdiLabel *view, id<SCValdiAnimatorProtocol> animator) {
        [view _updateTextGradientLayerWithAnimator:animator];
    } forKey:kTextGradientLayoutKey];

    return YES;
}

- (void)valdi_layoutTextGradientLayerWithAnimator:(id<SCValdiAnimatorProtocol>)animator
{
    [_textGradientHelper layoutInView:self animator:animator];
}

- (void)_updateTextGradientColorIfNeeded
{
    if ([_textGradientHelper updateColorIfNeeded]) {
        _needAttributedTextUpdate = YES;
    }
}

- (void)_updateTextGradientLayerWithAnimator:(id<SCValdiAnimatorProtocol>)animator
{
    if (![_textGradientHelper layoutIfNeededInView:self animator:animator]) {
        return;
    }
    _needAttributedTextUpdate = YES;
    [self setNeedsLayout];
}

+ (CGSize)valdi_onMeasureWithAttributes:(id<SCValdiViewLayoutAttributes>)attributes
                                   maxSize:(CGSize)maxSize
                               fontManager:(id<SCValdiFontManagerProtocol>)fontManager
                           traitCollection:(UITraitCollection *)traitCollection
{
    SCValdiFontAttributes *fontAttributes = ObjectAs([attributes valueForAttributeName:@"fontSpecs"], SCValdiFontAttributes);
    id text = [attributes valueForAttributeName:@"value"];

    return [SCValdiTextLayout measureSizeWithMaxSize:maxSize
                                      fontAttributes:fontAttributes
                                         fontManager:fontManager
                                                text:text
                                     traitCollection:traitCollection];
}

+ (void)bindAttributes:(id<SCValdiAttributesBinderProtocol>)attributesBinder
{
    id<SCValdiFontManagerProtocol> fontManager = [attributesBinder fontManager];

    [attributesBinder bindCompositeAttribute:@"fontSpecs" parts:[NSAttributedString valdiFontAttributes] withUntypedBlock:^BOOL(__kindof SCValdiLabel *view, id attributeValue, id<SCValdiAnimatorProtocol> animator) {
        [view valdi_setFontManager:fontManager];
        [view valdi_setFontAttributes:ObjectAs(attributeValue, SCValdiFontAttributes)];
        return YES;
    } resetBlock:^(SCValdiLabel *view, id<SCValdiAnimatorProtocol> animator) {
        [view valdi_setFontAttributes:nil];
    }];

    [attributesBinder bindAttribute:@"value" invalidateLayoutOnChange:YES withTextBlock:^BOOL(SCValdiLabel *view, id attributeValue, id<SCValdiAnimatorProtocol> animator) {
        [view valdi_setFontManager:fontManager];
        [view valdi_setText:attributeValue];
        return YES;
    } resetBlock:^(SCValdiLabel *view, id<SCValdiAnimatorProtocol> animator) {
        [view valdi_setText:nil];
    }];

    [attributesBinder bindAttribute:@"selectable"
        invalidateLayoutOnChange:NO
        withBoolBlock:^BOOL(SCValdiLabel *view, BOOL attributeValue, id<SCValdiAnimatorProtocol> animator) {
            [view valdi_setSelectable:attributeValue];
            return YES;
        }
        resetBlock:^(SCValdiLabel *view, id<SCValdiAnimatorProtocol> animator) {
            [view valdi_setSelectable:NO];
        }];

    [attributesBinder bindAttribute:@"selection"
        invalidateLayoutOnChange:NO
        withArrayBlock:^BOOL(SCValdiLabel *view, NSArray *attributeValue, id<SCValdiAnimatorProtocol> animator) {
            return [view valdi_setSelection:attributeValue];
        }
        resetBlock:^(SCValdiLabel *view, id<SCValdiAnimatorProtocol> animator) {
            [view valdi_setSelection:@[]];
        }];

    [attributesBinder bindAttribute:@"onSelectionChange"
        withFunctionBlock:^(SCValdiLabel *view, id<SCValdiFunction> attributeValue) {
            [view valdi_setOnSelectionChange:attributeValue];
        }
        resetBlock:^(SCValdiLabel *view) {
            [view valdi_setOnSelectionChange:nil];
        }];

    [attributesBinder bindAttribute:@"onTextSelectionMenu"
        withFunctionBlock:^(SCValdiLabel *view, id<SCValdiFunction> attributeValue) {
            [view valdi_setOnTextSelectionMenu:attributeValue];
        }
        resetBlock:^(SCValdiLabel *view) {
            [view valdi_setOnTextSelectionMenu:nil];
        }];

    [attributesBinder bindAttribute:@"onTextSelectionMenuAction"
        withFunctionBlock:^(SCValdiLabel *view, id<SCValdiFunction> attributeValue) {
            [view valdi_setOnTextSelectionMenuAction:attributeValue];
        }
        resetBlock:^(SCValdiLabel *view) {
            [view valdi_setOnTextSelectionMenuAction:nil];
        }];

    [attributesBinder bindAttribute:@"customUnderlineStyle"
        invalidateLayoutOnChange:NO
        withUntypedBlock:^BOOL(SCValdiLabel *view, id attributeValue, id<SCValdiAnimatorProtocol> animator) {
            [view valdi_setCustomUnderlineStyle:ObjectAs(attributeValue, SCValdiCustomUnderlineStyle)];
            return YES;
        }
        resetBlock:^(SCValdiLabel *view, id<SCValdiAnimatorProtocol> animator) {
            [view valdi_setCustomUnderlineStyle:nil];
        }];

    [attributesBinder bindAttribute:@"textDirection"
        invalidateLayoutOnChange:YES
        withStringBlock:^BOOL(SCValdiLabel *view, NSString *attributeValue, id<SCValdiAnimatorProtocol> animator) {
            return [view valdi_setTextDirection:attributeValue];
        }
        resetBlock:^(SCValdiLabel *view, id<SCValdiAnimatorProtocol> animator) {
            [view valdi_setTextDirection:nil];
        }];

    [attributesBinder registerPreprocessorForAttribute:@"customUnderlineStyle" enableCache:YES withBlock:^id(id value) {
        NSString *styleString = ObjectAs(value, NSString);
        if (!styleString) {
            return SCValdiResultFailure(@"customUnderlineStyle must be a string");
        }

        NSError *error = nil;
        SCValdiCustomUnderlineStyle *style = [SCValdiCustomUnderlineStyle styleWithString:styleString error:&error];
        if (!style) {
            return SCValdiResultFailure(error.localizedDescription ?: @"Invalid customUnderlineStyle");
        }

        return SCValdiResultSuccessWithData(style);
    }];

    [attributesBinder registerPreprocessorForAttribute:@"font" enableCache:YES withBlock:^id(id value) {
        return [SCValdiFont fontFromValdiAttribute:ObjectAs(value, NSString) fontManager:fontManager];
    }];

    [attributesBinder registerPreprocessorForAttribute:@"fontSpecs" enableCache:YES withBlock:^id(id value) {
        return [NSAttributedString fontAttributesWithCompositeValue:value];
    }];

    [attributesBinder bindAttribute:@"adjustsFontSizeToFitWidth"
        invalidateLayoutOnChange:YES
        withBoolBlock:^BOOL(UILabel *label, BOOL attributeValue, id<SCValdiAnimatorProtocol> animator) {
            label.adjustsFontSizeToFitWidth = attributeValue;
            return YES;
        }
        resetBlock:^(UILabel *label, id<SCValdiAnimatorProtocol> animator) {
            label.adjustsFontSizeToFitWidth = NO;
        }];

    [attributesBinder bindAttribute:@"minimumScaleFactor"
        invalidateLayoutOnChange:YES
        withDoubleBlock:^BOOL(UILabel *label, CGFloat attributeValue, id<SCValdiAnimatorProtocol> animator) {
            label.minimumScaleFactor = attributeValue;
            return YES;
        }
        resetBlock:^(UILabel *label, id<SCValdiAnimatorProtocol> animator) {
            label.minimumScaleFactor = 0;
        }];

    [attributesBinder bindAttribute:@"textGradient"
        invalidateLayoutOnChange:NO
        withArrayBlock:^BOOL(SCValdiLabel *view, NSArray *attributeValue, id<SCValdiAnimatorProtocol> animator) {
            return [view valdi_setTextGradient:attributeValue animator:animator];
        }
        resetBlock:^(SCValdiLabel *view, id<SCValdiAnimatorProtocol> animator) {
            [view valdi_setTextGradient:nil animator:animator];
        }];

    [attributesBinder bindCompositeAttribute:@"shadowAttributes"
                                       parts:[self _valdiShadowComponents]
                            withUntypedBlock:^BOOL(SCValdiLabel *label, id attributeValue, id<SCValdiAnimatorProtocol> animator) {
        NSArray *attributeValueArray = ObjectAs(attributeValue, NSArray);
        if (attributeValueArray.count != 2) {
            return NO;
        }

        NSArray<id> *textShadow = ObjectAs(attributeValueArray[0], NSArray);
        NSArray<id> *boxShadow = ObjectAs(attributeValueArray[1], NSArray);

        if (textShadow != nil && boxShadow != nil) {
            SCLogValdiError(@"Combining boxShadow and textShadow on the same label is not currently supported.");
            return NO;
        }

        if (boxShadow != nil) {
            return [label valdi_setBoxShadow:boxShadow animator:animator];
        } else {
            label.layer.shadowPath = nil;
        }

        return SCValdiSetTextHolderTextShadow(label, textShadow);
    }
        resetBlock:^(SCValdiLabel *label, id<SCValdiAnimatorProtocol> animator) {
            SCValdiResetTextHolderTextShadow(label);
    }];

    [attributesBinder setMeasureDelegate:^CGSize(id<SCValdiViewLayoutAttributes> attributes,
                                                 CGSize maxSize,
                                                 UITraitCollection *traitCollection) {
        return [SCValdiLabel valdi_onMeasureWithAttributes:attributes
                                                   maxSize:maxSize
                                               fontManager:fontManager
                                           traitCollection:traitCollection];
    }];
}

+ (NSArray<SCNValdiCoreCompositeAttributePart *> *)_valdiShadowComponents
{
    return @[
             [[SCNValdiCoreCompositeAttributePart alloc] initWithAttribute:@"textShadow"
                                                                     type:SCNValdiCoreAttributeTypeUntyped
                                                                 optional:YES
                                                 invalidateLayoutOnChange:NO],
             [[SCNValdiCoreCompositeAttributePart alloc] initWithAttribute:@"boxShadow"
                                                                     type:SCNValdiCoreAttributeTypeUntyped
                                                                 optional:YES
                                                 invalidateLayoutOnChange:NO],
             ];
}

- (void)updateLabelMode:(SCValdiTextMode)labelMode
{
    [self updateLabelMode:labelMode usesEffectsLayoutManager:NO];
}

- (void)updateLabelMode:(SCValdiTextMode)labelMode usesEffectsLayoutManager:(BOOL)usesEffectsLayoutManager
{
    BOOL isTextLayout = labelMode == SCValdiTextModeValdiTextLayout;
    BOOL isUsingEffectsLayoutManager = _textLayoutView.usesEffectsLayoutManager;
    if (_labelMode == labelMode && (!isTextLayout || isUsingEffectsLayoutManager == usesEffectsLayoutManager)) {
        return;
    }

    // Cleanup
    switch (_labelMode) {
        case SCValdiTextModeText:
            self.text = nil;
            break;
        case SCValdiTextModeAttributedText:
            [self _clearAttributedText];
            break;
        case SCValdiTextModeValdiTextLayout:
            if (labelMode == SCValdiTextModeValdiTextLayout) {
                break;
            }
            [_textLayoutView stopAnimations];
            [_textLayoutView removeFromSuperview];
            if (!_textLayoutView.selectable) {
                _textLayoutView = nil;
            }
            break;
    }

    // Setup
    _labelMode = labelMode;

    switch (labelMode) {
        case SCValdiTextModeText:
            break;
        case SCValdiTextModeAttributedText:
            break;
        case SCValdiTextModeValdiTextLayout:
            [self _ensureTextLayoutViewWithUsesEffectsLayoutManager:usesEffectsLayoutManager];
            _textLayoutView.frame = self.bounds;
            [_textLayoutView layoutIfNeeded];
            if (_textLayoutView.superview != self) {
                [self insertSubview:_textLayoutView atIndex:0];
            }
            break;
    }
}

- (SCValdiTextLayoutView *)_ensureTextLayoutViewWithUsesEffectsLayoutManager:(BOOL)usesEffectsLayoutManager
{
    if (!_textLayoutView) {
        _textLayoutView = [[SCValdiTextLayoutView alloc] initWithFrame:self.bounds
                                               usesEffectsLayoutManager:usesEffectsLayoutManager];
        _textLayoutView.delegate = self;
        _textLayoutView.defaultTextColor = self.textColor;
    } else if (_textLayoutView.usesEffectsLayoutManager != usesEffectsLayoutManager) {
        [_textLayoutView configureWithUsesEffectsLayoutManager:usesEffectsLayoutManager];
    }
    [_textLayoutView setTextAnimationViewNode:self.valdiViewNode];

    return _textLayoutView;
}

- (void)_applySelectionStateToTextLayoutView
{
    if (!_textLayoutView) {
        return;
    }

    [_textLayoutView setSelectable:_selectable];
    [_textLayoutView setOnSelectionChange:_onSelectionChange];
    [_textLayoutView setOnTextSelectionMenu:_onTextSelectionMenu];
    [_textLayoutView setOnTextSelectionMenuAction:_onTextSelectionMenuAction];
    if (_selection) {
        [_textLayoutView setSelection:_selection];
    }
}

- (void)_setNeedsAttributedTextUpdateForPendingSelectableTextLayoutViewIfNeeded
{
    if (!_selectable || _textLayoutView) {
        return;
    }

    _needAttributedTextUpdate = YES;
    [self setNeedsLayout];
}

#pragma mark - SCValdiTextLayoutViewDelegate

- (BOOL)textLayoutViewIsRightToLeft:(SCValdiTextLayoutView *)textLayoutView
{
    return self.valdiViewNode.isRightToLeft;
}

- (id<SCValdiContextProtocol>)valdiContextForTextLayoutView:(SCValdiTextLayoutView *)textLayoutView
{
    return self.valdiContext;
}

- (id<SCValdiViewNodeProtocol>)valdiViewNodeForTextLayoutView:(SCValdiTextLayoutView *)textLayoutView
{
    return self.valdiViewNode;
}

- (void)textLayoutViewDidInvalidateAnimatedTextProgress:(SCValdiTextLayoutView *)textLayoutView
{
    [self _updateInlineTextChildAnimations];
}

- (void)_clearAttributedText
{
    // There's a UIKit bug, where the label caches a set of "default attributes"
    // based on the `attributedText` that was previously set on it. Setting `attributedText`
    // to nil does not seem to clear the paragraphStyle from these cached attributes.
    // Calling the private API -[UILabel _setDefaultAttributes:nil] seem to help,
    // but in the interest of avoiding using a private system API we looked for an
    // alternative approach.
    //
    // Setting an attributed string value with an explicit default paragraph style,
    // then setting a nil `text` before setting a nil `attributedText` seems to do it.
    static dispatch_once_t onceToken;
    static NSAttributedString *cleanupAttributedString;
    dispatch_once(&onceToken, ^{
        NSDictionary *cleanupAttributes = @{
            NSParagraphStyleAttributeName: NSParagraphStyle.defaultParagraphStyle
        };
        // This doesn't seem to work correctly with an empty string value
        cleanupAttributedString = [[NSAttributedString alloc] initWithString:@"-"
                                                                  attributes:cleanupAttributes];
    });
    self.attributedText = cleanupAttributedString;
    self.text = nil;

    self.attributedText = nil;
}

- (void)didMoveToValdiContext:(id<SCValdiContextProtocol>)valdiContext
                      viewNode:(id<SCValdiViewNodeProtocol>)viewNode
{
    (void)valdiContext;
    [_textLayoutView setTextAnimationViewNode:viewNode];
}

- (BOOL)willEnqueueIntoValdiPool
{
    if (_labelMode != SCValdiTextModeText) {
        [self updateLabelMode:SCValdiTextModeText];
        _needAttributedTextUpdate = YES;
    }

    [_textLayoutView prepareForRecycling];

    return self.class == [SCValdiLabel class];
}

- (NSString *)accessibilityLabel
{
    if (_labelMode == SCValdiTextModeValdiTextLayout) {
        return _processedText.attributedString.string;
    }

    return [super accessibilityLabel];
}

- (UIAccessibilityTraits)accessibilityTraits
{
    UIAccessibilityTraits traits = [super accessibilityTraits];

    /* UILabel adds button when the text is empty, which we don't want */
    traits &= ~UIAccessibilityTraitButton;
    traits |= UIAccessibilityTraitStaticText;

    return traits;
}

@end
