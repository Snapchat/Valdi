/** Supported StyleX API for the Valdi portable type environment. */
import type { StyleXElementStyle } from './StyleXElementStyle';
import type { CSSProperties as BrowserCSSProperties } from './types/StyleXCSSTypes';
import type {
  CompiledStyles,
  InlineStyles,
  MapNamespace as BrowserMapNamespace,
  StaticStyles,
  StaticStylesWithout,
  StyleXArray,
  StyleXClassNameFor,
  StyleXStyles,
  StyleXStylesWithout,
  StyleXVar,
  Theme,
  VarGroup,
} from './types/StyleXTypes';

export type {
  CompiledStyles,
  InlineStyles,
  StaticStyles,
  StaticStylesWithout,
  StyleXArray,
  StyleXClassNameFor,
  StyleXStyles,
  StyleXStylesWithout,
  StyleXVar,
  Theme,
  VarGroup,
};

export type LengthUnit =
  | 'px'
  | 'pt'
  | 'em'
  | 'rem'
  | 'ch'
  | 'lh'
  | 'vw'
  | 'vh'
  | 'vmin'
  | 'vmax'
  | 'dvw'
  | 'dvh'
  | 'cqw'
  | 'cqh'
  | 'cqi'
  | 'cqb'
  | 'cqmin'
  | 'cqmax';
export type EnvironmentName = `--${string}` | `safe-area-inset-${'top' | 'right' | 'bottom' | 'left'}`;
export type Reference =
  | StyleXVar<unknown>
  | `var(--${string})`
  | `env(${EnvironmentName})`
  | `env(${EnvironmentName},${string})`;
/** Native consumers still validate expression dimensions, ranges, and substitutions. */
export type Calculation = `calc(${string})`;
export type NumericValue = number | `${number}` | Reference | Calculation;
export type Ratio = `${number}` | `${number} / ${number}` | `${number}/${number}`;
/** With auto, images prefer their intrinsic ratio over the authored fallback. */
export type AspectRatio = number | 'auto' | Ratio | `auto ${Ratio}` | `${Ratio} auto`;
export type Length = number | `${number}` | `${number}${LengthUnit}` | Reference | Calculation;
export type LengthPercentage = Length | `${number}%`;
export type TimeString = `${number}${'s' | 'ms'}` | Reference | Calculation;
/** Numeric times use milliseconds, matching StyleX's CSS serialization. */
export type Time = number | TimeString;
export type Angle = `${number}${'deg' | 'rad' | 'grad' | 'turn'}`;
type RotationAxis = 'x' | 'y' | 'z';
type Rotate = 'none' | Angle | `${RotationAxis} ${Angle}` | `${Angle} ${RotationAxis}`;
type ScaleFactor = `${number}` | `${number}%` | Calculation;
type Scale =
  | 'none'
  | NumericValue
  | `${number}%`
  | `${ScaleFactor} ${ScaleFactor}`
  | `${ScaleFactor} ${ScaleFactor} ${ScaleFactor}`;
export type TransformFunction =
  | 'translate'
  | 'translateX'
  | 'translateY'
  | 'scale'
  | 'scaleX'
  | 'scaleY'
  | 'rotate'
  | 'rotateZ'
  | 'rotateX'
  | 'rotateY'
  | 'translateZ'
  | 'translate3d'
  | 'scaleZ'
  | 'scale3d'
  | 'perspective'
  | 'matrix3d'
  | 'skewX'
  | 'skewY';
export type Transform = 'none' | Reference | `${TransformFunction}(${string})${string}`;
export type Easing =
  | 'linear'
  | 'ease'
  | 'ease-in'
  | 'ease-out'
  | 'ease-in-out'
  | 'step-start'
  | 'step-end'
  | `cubic-bezier(${number},${string})`
  | `steps(${number}${string})`
  | `linear(${string})`
  | Reference;
export type Track = LengthPercentage | `${number}fr` | 'auto' | 'max-content' | 'fit-content' | 'stretch';
export type Tracks =
  | 'none'
  | Track
  | `minmax(${string})${string}`
  | `repeat(${string})${string}`
  | `${Track} ${string}`;
/** CSS color; native supports currentColor, light-dark(), and color-mix() in srgb or oklab with one or more colors. */
export type Color = string;

type LengthProperties =
  | SizeProperty
  | 'marginTop'
  | 'marginRight'
  | 'marginBottom'
  | 'marginLeft'
  | 'marginInlineStart'
  | 'marginInlineEnd'
  | 'marginBlockStart'
  | 'marginBlockEnd'
  | 'paddingTop'
  | 'paddingRight'
  | 'paddingBottom'
  | 'paddingLeft'
  | 'paddingInlineStart'
  | 'paddingInlineEnd'
  | 'paddingBlockStart'
  | 'paddingBlockEnd'
  | 'rowGap'
  | 'columnGap'
  | 'top'
  | 'right'
  | 'bottom'
  | 'left'
  | 'insetInlineStart'
  | 'insetInlineEnd'
  | 'insetBlockStart'
  | 'insetBlockEnd'
  | 'outlineWidth'
  | 'outlineOffset'
  | 'borderTopWidth'
  | 'borderRightWidth'
  | 'borderBottomWidth'
  | 'borderLeftWidth'
  | 'borderInlineStartWidth'
  | 'borderInlineEndWidth'
  | 'borderBlockStartWidth'
  | 'borderBlockEndWidth'
  | 'borderTopLeftRadius'
  | 'borderTopRightRadius'
  | 'borderBottomRightRadius'
  | 'borderBottomLeftRadius'
  | 'borderStartStartRadius'
  | 'borderStartEndRadius'
  | 'borderEndStartRadius'
  | 'borderEndEndRadius';
type LengthShorthands =
  | 'margin'
  | 'marginInline'
  | 'marginBlock'
  | 'padding'
  | 'paddingInline'
  | 'paddingBlock'
  | 'gap'
  | 'inset'
  | 'insetInline'
  | 'insetBlock'
  | 'borderRadius';
type ColorProperties =
  | 'outlineColor'
  | 'borderInlineColor'
  | 'borderBlockColor'
  | 'borderTopColor'
  | 'borderRightColor'
  | 'borderBottomColor'
  | 'borderLeftColor'
  | 'borderInlineStartColor'
  | 'borderInlineEndColor'
  | 'borderBlockStartColor'
  | 'borderBlockEndColor'
  | 'color'
  | 'backgroundColor'
  | 'caretColor'
  | 'borderColor'
  | 'textDecorationColor'
  | 'WebkitTextFillColor'
  | 'WebkitTextStrokeColor';
type NumberProperties = 'opacity' | 'flexGrow' | 'flexShrink' | 'readingOrder';
type TrackProperties = 'gridTemplateRows' | 'gridTemplateColumns' | 'gridAutoRows' | 'gridAutoColumns';
type LengthKeyword = 'auto' | 'max-content' | 'fit-content' | 'stretch';
type PreferredSizeProperty = 'width' | 'height' | 'inlineSize' | 'blockSize';
type MaxSizeProperty = 'maxWidth' | 'maxHeight' | 'maxInlineSize' | 'maxBlockSize';
type SizeProperty =
  | PreferredSizeProperty
  | 'minWidth'
  | 'minHeight'
  | MaxSizeProperty
  | 'flexBasis'
  | 'minInlineSize'
  | 'minBlockSize';
type InsetProperty = `inset${string}` | 'top' | 'right' | 'bottom' | 'left';
type AutoLengthProperty = `margin${string}` | InsetProperty;
type AbsoluteLength = `${number}${'in' | 'cm' | 'mm' | 'q' | 'Q' | 'pc'}`;
type TableSpacingLength = '0' | `${number}${'px' | 'pt' | 'em' | 'rem' | 'ch' | 'lh'}`;

/** Sizes and box edges use the native layout expression parser. */
type PropertyLength<Key> =
  | LengthPercentage
  | (Key extends SizeProperty | AutoLengthProperty | `padding${string}`
      ? AbsoluteLength | `${'min' | 'max' | 'clamp'}(${string})`
      : never)
  | (Key extends Exclude<SizeProperty, 'flexBasis'> | AutoLengthProperty ? `anchor-size(${string})` : never)
  | (Key extends InsetProperty ? `anchor(${string})` : never);
type LengthList = LengthPercentage | `${LengthPercentage} ${string}`;
type ContentPosition = 'start' | 'end' | 'flex-start' | 'flex-end' | 'center';
type ContentDistribution = 'space-between' | 'space-around' | 'space-evenly' | 'stretch';
type Alignment = 'normal' | 'baseline' | ContentPosition | ContentDistribution;
type ItemAlignment = 'normal' | 'stretch' | 'baseline' | ContentPosition;
type SelfAlignment = 'auto' | 'anchor-center' | ItemAlignment;
type Overflow = 'visible' | 'hidden' | 'auto' | 'clip';
type Overscroll = 'auto' | 'contain' | 'none';
type LocalResource = `url(#${string})` | `url('#${string}')` | `url("#${string}")`;
type FlexDirection = 'row' | 'row-reverse' | 'column' | 'column-reverse';
type FlexWrap = 'nowrap' | 'wrap' | 'wrap-reverse';
type BorderStyle = 'none' | 'hidden' | 'solid' | 'dashed' | 'dotted';
/** Numeric widths use CSS pixels. Native validates CSS shorthand strings when applying them. */
type BorderShorthand = number | string;
type GridLine = number | `${number}` | `span ${number}` | 'auto';
type GridPlacement = GridLine | `${GridLine} / ${GridLine}`;
type GridArea = GridLine | `${GridLine} / ${string}`;
type GridTemplate = 'none' | `${Tracks} / ${Tracks}`;
type HorizontalPosition = 'left' | 'center' | 'right';
type VerticalPosition = 'top' | 'center' | 'bottom';
type PositionKeyword = HorizontalPosition | VerticalPosition;
type ObjectPositionOffset = '0' | `${number}${'px' | 'pt'}`;
type HorizontalObjectPosition = HorizontalPosition | `${number}%`;
type VerticalObjectPosition = VerticalPosition | `${number}%`;
type SVGLength = number | `${number}` | `${number}${'px' | 'pt' | 'em' | 'rem' | 'ch' | 'lh' | '%'}`;
type SVGOpacity = number | `${number}` | `${number}%`;
type Gradient = `${'linear-gradient' | 'radial-gradient' | 'conic-gradient'}(${string})`;
type MaskImage = 'none' | LocalResource | Gradient;
type MaskMode = 'match-source' | 'alpha' | 'luminance';
type AlignmentPair = Alignment | `${Alignment} ${Alignment}`;
type Shadow = 'none' | `${Length} ${string}` | `inset ${Length} ${string}`;
type ListStyleType = 'disc' | 'circle' | 'square' | 'decimal' | 'none';
type ListStylePosition = 'inside' | 'outside';
type ListStyle =
  | ListStyleType
  | ListStylePosition
  | `${ListStyleType} ${ListStylePosition}`
  | `${ListStylePosition} ${ListStyleType}`;
/** none, or counter names with optional integer values; CSS grammar is validated by the consumer. */
type CounterDeclarations = string;
type QuotedString = `"${string}"` | `'${string}'`;
type CounterFunction = `${'counter' | 'counters'}(${string})`;
type ContentItem = QuotedString | CounterFunction;
type CSSWhitespace = ' ' | '\t' | '\n' | '\r' | '\f';
type ContentQuote = '"' | "'";
type ContentEscape = '\\';
// The create checker validates literal item boundaries within this contextual envelope.
type GeneratedContent = 'normal' | 'none' | `${ContentItem}${string}` | `${CSSWhitespace}${string}`;
type TrimCSSWhitespace<Value extends string> = Value extends `${CSSWhitespace}${infer Rest}`
  ? TrimCSSWhitespace<Rest>
  : Value extends `${infer Rest}${CSSWhitespace}`
    ? TrimCSSWhitespace<Rest>
    : Value;
type EndsInContentEscape<Value extends string> = Value extends `${infer Rest}${ContentEscape}${ContentEscape}`
  ? EndsInContentEscape<Rest>
  : Value extends `${string}${ContentEscape}`
    ? true
    : false;
type QuotedContentTail<
  Value extends string,
  Quote extends ContentQuote,
> = Value extends `${infer Text}${Quote}${infer Rest}`
  ? EndsInContentEscape<Text> extends true
    ? QuotedContentTail<Rest, Quote>
    : Rest
  : never;
// Counter arguments stay opaque; only delimiters are scanned to find the next item.
type CounterContentTail<Value extends string, Depth extends unknown[]> = string extends Value
  ? string
  : Value extends `${ContentEscape}${infer _Escaped}${infer Rest}`
    ? CounterContentTail<Rest, Depth>
    : Value extends `${infer Quote extends ContentQuote}${infer Rest}`
      ? CounterContentTail<QuotedContentTail<Rest, Quote>, Depth>
      : Value extends `(${infer Rest}`
        ? CounterContentTail<Rest, [unknown, ...Depth]>
        : Value extends `)${infer Rest}`
          ? Depth extends [unknown, ...infer ParentDepth]
            ? CounterContentTail<Rest, ParentDepth>
            : Rest
          : Value extends `${infer _Character}${infer Rest}`
            ? CounterContentTail<Rest, Depth>
            : never;
type ContentItemTail<Value extends string> = Value extends `${infer Quote extends ContentQuote}${infer Rest}`
  ? QuotedContentTail<Rest, Quote>
  : Value extends `${'counter' | 'counters'}(${infer Rest}`
    ? CounterContentTail<Rest, []>
    : never;
type ValidContentSequence<Value extends string> = string extends Value
  ? true
  : Value extends ''
    ? true
    : Value extends `${CSSWhitespace}${infer Rest}`
      ? ValidContentSequence<Rest>
      : ContentItemTail<Value> extends infer Rest extends string
        ? [Rest] extends [never]
          ? false
          : ValidContentSequence<Rest>
        : false;
type CheckedContentValue<Value, AllowWebOnly extends boolean> = Value extends Reference | 'normal' | 'none'
  ? Value
  : Value extends string
    ? TrimCSSWhitespace<Value> extends ''
      ? never
      : TrimCSSWhitespace<Value> extends 'normal' | 'none'
        ? Value
        : true extends ValidContentSequence<TrimCSSWhitespace<Value>>
          ? Value
          : never
    : Value extends object
      ? {
          readonly [Key in keyof Value]: AllowWebOnly extends true
            ? Key extends WebOnlyCondition
              ? Value[Key]
              : CheckedContentValue<Value[Key], AllowWebOnly>
            : CheckedContentValue<Value[Key], AllowWebOnly>;
        }
      : Value;

/** These browser hints and controls only affect web rendering. */
type WebOnlyProperties = Pick<BrowserCSSProperties, 'resize' | 'willChange'>;

/** Properties accepted in portable StyleX rules. */
export type CSSProperties = Readonly<
  {
    [Key in LengthProperties]?:
      | PropertyLength<Key>
      | (Key extends MaxSizeProperty ? 'none' : never)
      | (Key extends PreferredSizeProperty ? 'min-content' : never)
      | (Key extends SizeProperty ? LengthKeyword : Key extends AutoLengthProperty ? 'auto' : never);
  } & {
    [Key in LengthShorthands]?:
      | PropertyLength<Key>
      | `${PropertyLength<Key>} ${string}`
      | (Key extends AutoLengthProperty ? 'auto' | `auto ${string}` : never);
  } & Partial<Record<ColorProperties, Color>> &
    Partial<Record<NumberProperties, NumericValue>> &
    Partial<Record<TrackProperties, Tracks>> &
    WebOnlyProperties & {
      colorScheme?: 'light' | 'dark' | 'light dark' | 'inherit';
      /** Web-only browser control appearance; native Valdi does not implement this property. */
      appearance?: 'auto' | 'none' | 'textfield';
      display?:
        | 'contents'
        | 'flex'
        | 'grid'
        | 'inline'
        | 'inline-flex'
        | 'list-item'
        | 'none'
        | 'table'
        | 'table-header-group'
        | 'table-row-group'
        | 'table-footer-group'
        | 'table-row'
        | 'table-cell';
      position?: 'relative' | 'absolute' | 'sticky';
      anchorName?: 'none' | `--${string}`;
      anchorScope?: 'none' | 'all' | `--${string}`;
      positionAnchor?: 'auto' | `--${string}`;
      positionArea?: string;
      positionTryFallbacks?: string;
      positionVisibility?: 'always' | 'anchors-visible';
      direction?: 'ltr' | 'rtl';
      boxSizing?: 'content-box' | 'border-box';
      zIndex?: NumericValue | 'auto';
      flexDirection?: FlexDirection;
      flexWrap?: FlexWrap;
      flexFlow?: FlexDirection | FlexWrap | `${FlexDirection} ${FlexWrap}` | `${FlexWrap} ${FlexDirection}`;
      flex?: number | 'none' | 'auto' | `${number} ${number}` | `${number} ${number} ${LengthPercentage | 'auto'}`;
      alignItems?: ItemAlignment;
      alignSelf?: SelfAlignment;
      /** Native textarea content also accepts overflow-safe vertical alignment. */
      alignContent?: Alignment | 'safe center' | 'safe end';
      justifyContent?: Exclude<Alignment, 'baseline'>;
      justifyItems?: ItemAlignment | 'left' | 'right';
      justifySelf?: SelfAlignment | 'left' | 'right';
      placeItems?: AlignmentPair | `${ItemAlignment} ${'left' | 'right'}`;
      placeSelf?: AlignmentPair | SelfAlignment | `${SelfAlignment} ${SelfAlignment | 'left' | 'right'}`;
      placeContent?: AlignmentPair;
      aspectRatio?: AspectRatio;
      gridAutoFlow?: 'row' | 'column' | 'dense' | 'row dense' | 'column dense' | 'dense row' | 'dense column';
      grid?: string;
      gridTemplate?: GridTemplate;
      gridArea?: GridArea;
      gridRow?: GridPlacement;
      gridColumn?: GridPlacement;
      gridRowStart?: GridLine;
      gridRowEnd?: GridLine;
      gridColumnStart?: GridLine;
      gridColumnEnd?: GridLine;
      /** Native supports one linear, radial, or conic gradient. */
      backgroundImage?: 'none' | Gradient;
      backgroundPosition?: number | string;
      backgroundRepeat?:
        | 'repeat'
        | 'no-repeat'
        | 'repeat-x'
        | 'repeat-y'
        | 'space'
        | 'round'
        | `${'repeat' | 'no-repeat' | 'space' | 'round'} ${'repeat' | 'no-repeat' | 'space' | 'round'}`;
      backgroundSize?: number | string;
      backgroundOrigin?: 'border-box' | 'padding-box' | 'content-box';
      /** A color or a single gradient layer with optional position, size, repeat, and box keywords. */
      background?: string;
      /** Native text clipping uses one text flow on this element or a direct child. */
      backgroundClip?: 'border-box' | 'padding-box' | 'content-box' | 'text';
      borderWidth?: number | string;
      borderInlineWidth?: number | string;
      borderBlockWidth?: number | string;
      borderStyle?: BorderStyle;
      borderInline?: BorderShorthand;
      borderInlineStyle?: 'none' | 'hidden' | 'solid';
      borderBlock?: BorderShorthand;
      borderBlockStyle?: 'none' | 'hidden' | 'solid';
      borderTop?: BorderShorthand;
      borderTopStyle?: 'none' | 'hidden' | 'solid';
      borderRight?: BorderShorthand;
      borderRightStyle?: 'none' | 'hidden' | 'solid';
      borderBottom?: BorderShorthand;
      borderBottomStyle?: 'none' | 'hidden' | 'solid';
      borderLeft?: BorderShorthand;
      borderLeftStyle?: 'none' | 'hidden' | 'solid';
      borderInlineStart?: BorderShorthand;
      borderInlineStartStyle?: 'none' | 'hidden' | 'solid';
      borderInlineEnd?: BorderShorthand;
      borderInlineEndStyle?: 'none' | 'hidden' | 'solid';
      borderBlockStart?: BorderShorthand;
      borderBlockStartStyle?: 'none' | 'hidden' | 'solid';
      borderBlockEnd?: BorderShorthand;
      borderBlockEndStyle?: 'none' | 'hidden' | 'solid';
      outline?: BorderShorthand;
      outlineStyle?: 'none' | 'solid';
      border?: BorderShorthand;
      boxShadow?: Shadow;
      textShadow?: Shadow;
      clipPath?: 'none' | LocalResource | `${'inset' | 'circle' | 'ellipse' | 'polygon' | 'path'}(${string})`;
      mask?: MaskImage | `${MaskImage} ${MaskMode}` | `${MaskMode} ${MaskImage}`;
      maskImage?: MaskImage;
      maskClip?: 'border-box' | 'padding-box' | 'content-box' | 'text';
      WebkitMaskClip?: 'border-box' | 'padding-box' | 'content-box' | 'text';
      maskMode?: MaskMode;
      /** Image and subtree filters retain native host availability restrictions. */
      filter?: string;
      /** SnapDrawing supports backdrop filters; UIKit supports adjustable blur and Android skips backdrop filtering. */
      backdropFilter?: string;
      /** SnapDrawing, Android 10+, and UIKit support blend modes. UIKit blends within the native parent layer. */
      mixBlendMode?:
        | 'normal'
        | 'multiply'
        | 'screen'
        | 'overlay'
        | 'darken'
        | 'lighten'
        | 'color-dodge'
        | 'color-burn'
        | 'hard-light'
        | 'soft-light'
        | 'difference'
        | 'exclusion'
        | 'hue'
        | 'saturation'
        | 'color'
        | 'luminosity'
        | 'plus-lighter';
      /** SnapDrawing, Android, and UIKit support isolated groups. */
      isolation?: 'auto' | 'isolate';
      overflow?: Overflow | `${Overflow} ${Overflow}`;
      overflowX?: Overflow;
      overflowY?: Overflow;
      overflowClipMargin?: Length;
      overscrollBehavior?: Overscroll | `${Overscroll} ${Overscroll}`;
      overscrollBehaviorX?: Overscroll;
      overscrollBehaviorY?: Overscroll;
      /** Web only. The browser controls programmatic scrolling. */
      scrollBehavior?: 'auto' | 'smooth';
      /** Thin scrollbars are web-only. Native uses its normal indicator width. */
      scrollbarWidth?: 'auto' | 'thin' | 'none';
      scrollMargin?: Length | `${Length} ${string}`;
      scrollMarginTop?: Length;
      scrollMarginRight?: Length;
      scrollMarginBottom?: Length;
      scrollMarginLeft?: Length;
      scrollMarginInline?: Length | `${Length} ${string}`;
      scrollMarginBlock?: Length | `${Length} ${string}`;
      scrollMarginInlineStart?: Length;
      scrollMarginInlineEnd?: Length;
      scrollMarginBlockStart?: Length;
      scrollMarginBlockEnd?: Length;
      scrollPadding?: LengthPercentage | 'auto' | `${LengthPercentage | 'auto'} ${string}`;
      scrollPaddingTop?: LengthPercentage | 'auto';
      scrollPaddingRight?: LengthPercentage | 'auto';
      scrollPaddingBottom?: LengthPercentage | 'auto';
      scrollPaddingLeft?: LengthPercentage | 'auto';
      scrollPaddingInline?: LengthPercentage | 'auto' | `${LengthPercentage | 'auto'} ${string}`;
      scrollPaddingBlock?: LengthPercentage | 'auto' | `${LengthPercentage | 'auto'} ${string}`;
      scrollPaddingInlineStart?: LengthPercentage | 'auto';
      scrollPaddingInlineEnd?: LengthPercentage | 'auto';
      scrollPaddingBlockStart?: LengthPercentage | 'auto';
      scrollPaddingBlockEnd?: LengthPercentage | 'auto';
      scrollSnapType?: 'none' | 'x mandatory' | 'y mandatory' | 'x proximity' | 'y proximity';
      scrollSnapAlign?: 'none' | 'start' | 'center' | 'end';
      /** Apply to boxes or whole text flows; native inline formatting spans inherit their flow's visibility. */
      visibility?: 'hidden' | 'visible';
      pointerEvents?: 'auto' | 'none';
      cursor?:
        | 'inherit'
        | 'auto'
        | 'default'
        | 'pointer'
        | 'text'
        | 'not-allowed'
        | 'grab'
        | 'grabbing'
        | 'col-resize'
        | 'row-resize'
        | 'progress';
      readingFlow?: 'normal' | 'source-order';
      transform?: Transform;
      /** Defaults to flat. Native preserve-3d groups are transparent layout containers. */
      transformStyle?: 'flat' | 'preserve-3d';
      /** Omit to restore two-sided rendering. */
      backfaceVisibility?: 'hidden';
      /** Projects children around perspectiveOrigin. */
      perspective?: Length | AbsoluteLength | 'none';
      perspectiveOrigin?: number | string;
      translate?: LengthList | 'none';
      rotate?: Rotate;
      scale?: Scale;
      transformOrigin?: number | string;
      objectFit?: 'fill' | 'contain' | 'cover' | 'none' | 'scale-down';
      objectPosition?:
        | LengthList
        | PositionKeyword
        | `${HorizontalObjectPosition | ObjectPositionOffset} ${VerticalObjectPosition | ObjectPositionOffset}`
        | `${VerticalObjectPosition} ${HorizontalObjectPosition}`;
      font?: 'inherit';
      fontSize?: LengthPercentage | 'inherit';
      /** CSS family list. Valdi selects the first available family; native glyph fallback remains platform-owned. */
      fontFamily?: string;
      fontWeight?: number | `${number}` | 'normal' | 'bold' | 'inherit';
      fontStyle?: 'normal' | 'italic' | 'inherit';
      fontVariantNumeric?: 'normal' | 'tabular-nums' | 'inherit';
      textDecoration?: 'none' | 'underline' | 'line-through' | 'inherit';
      textDecorationLine?: 'none' | 'underline' | 'line-through' | 'inherit';
      textTransform?: 'none' | 'uppercase' | 'lowercase' | 'capitalize' | 'inherit';
      textDecorationSkipInk?: 'auto' | 'none' | 'inherit';
      textDecorationStyle?: 'solid' | 'dashed' | 'dotted' | 'inherit';
      textDecorationThickness?: LengthPercentage | 'auto' | 'from-font' | 'inherit';
      textUnderlineOffset?: LengthPercentage | 'auto' | 'inherit';
      textUnderlinePosition?: 'auto' | 'from-font' | 'inherit';
      WebkitTextStrokeWidth?: Length;
      boxDecorationBreak?: 'slice' | 'clone';
      verticalAlign?:
        | 'baseline'
        | 'sub'
        | 'super'
        | 'text-top'
        | 'text-bottom'
        | 'middle'
        | 'top'
        | 'bottom'
        | 'inherit'
        | LengthPercentage;
      userSelect?: 'auto' | 'text' | 'none' | 'all';
      whiteSpace?: 'normal' | 'nowrap' | 'pre' | 'pre-wrap' | 'pre-line' | 'break-spaces' | 'inherit';
      lineHeight?: Length | 'normal' | 'inherit';
      letterSpacing?: Length | 'normal' | 'inherit';
      textAlign?: 'start' | 'end' | 'left' | 'right' | 'center' | 'justify' | 'inherit';
      textOverflow?: 'clip' | 'ellipsis' | 'inherit';
      overflowWrap?: 'normal' | 'break-word' | 'anywhere' | 'inherit';
      /** Native Elements support generated content on ::before, ::after, and ::marker. */
      listStyle?: ListStyle;
      listStyleType?: ListStyleType;
      listStylePosition?: ListStylePosition;
      counterReset?: CounterDeclarations;
      counterIncrement?: CounterDeclarations;
      counterSet?: CounterDeclarations;
      content?: GeneratedContent;
      /** Applies to native table elements. */
      tableLayout?: 'auto' | 'fixed';
      captionSide?: 'top' | 'bottom';
      borderCollapse?: 'separate' | 'collapse';
      borderSpacing?: number | TableSpacingLength | `${TableSpacingLength} ${TableSpacingLength}`;
      /** Applies to native input and textarea elements. */
      fieldSizing?: 'fixed' | 'content';
      lineClamp?: number | `${number}` | `${number} no-ellipsis` | 'none';
      /** Alias of lineClamp; an explicit lineClamp value takes precedence. */
      WebkitLineClamp?: number | `${number}` | 'none';
      containerType?: 'normal' | 'inline-size' | 'size';
      /** Presentation properties for native SVG elements and resources. */
      fill?: Color;
      fillOpacity?: SVGOpacity;
      /** Solid color or none; native gradient resources apply only to fill. */
      stroke?: Color;
      strokeOpacity?: SVGOpacity;
      strokeWidth?: SVGLength;
      strokeDashoffset?: SVGLength;
      strokeDasharray?: 'none' | SVGLength | `${SVGLength} ${string}` | `${SVGLength},${string}`;
      strokeLinecap?: 'butt' | 'round' | 'square';
      strokeLinejoin?: 'miter' | 'round' | 'bevel';
      vectorEffect?: 'none' | 'non-scaling-stroke';
      clipRule?: 'nonzero' | 'evenodd';
      stopColor?: Color;
      stopOpacity?: SVGOpacity;
      floodColor?: Color;
      floodOpacity?: SVGOpacity;
      maskType?: 'alpha' | 'luminance';
      colorInterpolationFilters?: 'linearRGB' | 'sRGB';
      animationName?: AnimationName | 'none';
      animationDuration?: Time;
      animationDelay?: Time;
      animationTimingFunction?: Easing;
      animationIterationCount?: NumericValue | 'infinite';
      animationDirection?: 'normal' | 'reverse' | 'alternate' | 'alternate-reverse';
      animationFillMode?: 'none' | 'forwards' | 'backwards' | 'both';
      animationPlayState?: 'running' | 'paused';
      transition?: string;
      transitionProperty?: string;
      transitionDuration?: Time | `${TimeString},${string}`;
      transitionDelay?: Time | `${TimeString},${string}`;
      transitionTimingFunction?: Easing | `${Easing},${string}`;
      [name: `--${string}`]: string | number | undefined;
    }
>;

type SizeFeature = 'width' | 'height' | 'min-width' | 'min-height' | 'max-width' | 'max-height';
type ContainerFeature =
  | SizeFeature
  | 'inline-size'
  | 'block-size'
  | 'min-inline-size'
  | 'max-inline-size'
  | 'min-block-size'
  | 'max-block-size';
type QueryThreshold = '0' | `${number}px` | `${number}rem`;
type MediaFeature =
  | `(${SizeFeature}: ${QueryThreshold})`
  | `(prefers-color-scheme: ${'dark' | 'light'})`
  | `(color-gamut: ${'srgb' | 'p3' | 'rec2020'})`
  | `(prefers-contrast: ${'more' | 'less' | 'no-preference'})`
  | `(prefers-reduced-motion: ${'reduce' | 'no-preference'})`
  | `(forced-colors: ${'active' | 'none'})`
  | `(hover: ${'hover' | 'none'})`
  | `(pointer: ${'fine' | 'coarse' | 'none'})`
  | `(min-resolution: ${number}dppx)`;
type ChildAtom = ':first-child' | ':last-child' | ':only-child' | ':empty';
type StateAtom =
  | ':hover'
  | ':active'
  | ':enabled'
  | ':disabled'
  | ':focus'
  | ':focus-visible'
  | ':focus-within'
  | ':popover-open'
  | `:dir(${'ltr' | 'rtl'})`;
type ChildIndexName = ':nth-child' | ':nth-last-child';
type SelectorAtom = StateAtom | ChildAtom | `${ChildIndexName}(${string})`;
type SelectorListName = ':is' | ':not';
type SelectorTerm<Atom extends string> =
  | Atom
  | `${SelectorListName}(${Atom | `${SelectorListName}(${string})`}${'' | `:${string}` | `,${string}` | `${CSSWhitespace}${string}`})`
  | `${SelectorListName}(${CSSWhitespace}${string})`;
type SelectorCondition<Atom extends string> = SelectorTerm<Atom> | `${SelectorTerm<Atom>}:${string}`;
type SkipSpace<S extends string> = S extends `${CSSWhitespace}${infer Rest}` ? SkipSpace<Rest> : S;
// Consume :focus-visible and :focus-within before their shared :focus prefix.
type StateAtomTail<S extends string> = S extends `${Exclude<StateAtom, ':focus'>}${infer Rest}`
  ? Rest
  : S extends `:focus${infer Rest}`
    ? Rest
    : false;

// Consume one pseudo-class, then resume the compound or its enclosing selector list.
type ValidSelector<
  S extends string,
  Open extends string,
  Structural extends boolean,
> = S extends `${SelectorListName}(${infer Args}`
  ? ValidSelector<SkipSpace<Args>, `)${Open}`, Structural>
  : StateAtomTail<S> extends infer Rest extends string
    ? ValidSelectorTail<Rest, Open, Structural>
    : Structural extends true
      ? S extends `${ChildAtom}${infer Rest}`
        ? ValidSelectorTail<Rest, Open, Structural>
        : S extends `${ChildIndexName}(${infer Index})${infer Rest}`
          ? IsChildIndex<Lowercase<TrimCSSWhitespace<Index>>> extends true
            ? ValidSelectorTail<Rest, Open, Structural>
            : false
          : false
      : false;
type ValidSelectorTail<S extends string, Open extends string, Structural extends boolean> = S extends `:${string}`
  ? ValidSelector<S, Open, Structural>
  : Open extends `)${infer Outer}`
    ? SkipSpace<S> extends `,${infer Next}`
      ? ValidSelector<SkipSpace<Next>, Open, Structural>
      : SkipSpace<S> extends `)${infer Rest}`
        ? ValidSelectorTail<Rest, Outer, Structural>
        : false
    : S extends ''
      ? true
      : false;
export type Condition =
  | `@supports ${string}`
  | `@supports(${string}`
  | SelectorCondition<SelectorAtom>
  | `@media ${MediaFeature}${'' | ` and (${string})` | `,${string}`}`
  | `@container (${ContainerFeature}: ${QueryThreshold})${'' | ` and (${string})`}`;
// Check literal An+B keys at the same boundary as other referenced style and token keys.
type Digit = '0' | '1' | '2' | '3' | '4' | '5' | '6' | '7' | '8' | '9';
type IsDigits<S extends string> = S extends `${Digit}${infer Tail}` ? (Tail extends '' ? true : IsDigits<Tail>) : false;
type Unsigned<S extends string> = S extends `${'+' | '-'}${infer Rest}` ? Rest : S;
type IsCoefficient<S extends string> = S extends '' | '+' | '-' ? true : IsDigits<Unsigned<S>>;
type IsOffset<S extends string> = S extends ''
  ? true
  : S extends `${'+' | '-'}${infer Rest}`
    ? IsDigits<TrimCSSWhitespace<Rest>>
    : false;
type IsChildIndex<S extends string> = S extends 'odd' | 'even'
  ? true
  : S extends `${infer A}n${infer B}`
    ? IsCoefficient<A> extends true
      ? IsOffset<TrimCSSWhitespace<B>>
      : false
    : IsDigits<Unsigned<S>>;
type CheckedCondition<Key, Structural extends boolean> = Key extends 'default' | Condition
  ? // An annotated ConditionalValue has template index signatures. Only literal keys have a selector to parse.
    {} extends Record<Key, never>
    ? Key
    : Key extends `:${string}`
      ? ValidSelector<Key, '', Structural> extends true
        ? Key
        : never
      : Key
  : never;
// Inferred public create() results can name this branch shape in declaration output.
export type ConditionalBranches<T, Allowed extends string, Extra> = {
  readonly [Key in 'default' | Allowed]?: T | (ConditionalBranches<T, Allowed, Extra> & Extra);
};
export type ConditionalValue<T, Allowed extends Condition = Condition> = T | ConditionalBranches<T, Allowed, {}>;

/** Browser-only styling hooks; these branches have no effect on native elements. */
export type WebOnlyCondition =
  | '::-webkit-inner-spin-button'
  | '::-webkit-outer-spin-button'
  | '::-webkit-resizer'
  | ':-webkit-autofill'
  | ':-webkit-autofill::first-line';
type WebOnlyPseudoElement = Exclude<WebOnlyCondition, ':-webkit-autofill'>;
type PortablePseudoElement = '::marker' | '::before' | '::after' | '::placeholder';
type MarkerProperty =
  | 'content'
  | 'color'
  | 'fontFamily'
  | 'fontSize'
  | 'fontStyle'
  | 'fontWeight'
  | 'fontVariantNumeric'
  | 'whiteSpace'
  | 'direction'
  | `animation${string}`
  | `transition${string}`;
type SelectionProperty =
  | 'color'
  | 'backgroundColor'
  | 'textDecoration'
  | 'textDecorationLine'
  | 'textDecorationColor'
  | 'textDecorationStyle'
  | 'textDecorationThickness'
  | 'textDecorationSkipInk'
  | 'textUnderlineOffset'
  | 'textUnderlinePosition';
type PropertyPseudoElement<Key> =
  | '::before'
  | '::after'
  | (Key extends MarkerProperty ? '::marker' : never)
  | (Key extends 'color' ? '::placeholder' : never)
  | (Key extends SelectionProperty ? '::selection' : never);
type SelectorBlock = WebOnlyCondition | PortablePseudoElement;
type PortableValue<Key> = Key extends keyof CSSProperties ? CSSProperties[Key] | null | Reference : null;
type BrowserValue<Key> = Key extends keyof BrowserCSSProperties
  ? BrowserCSSProperties[Key] | null | Reference
  : PortableValue<Key>;
// Autofill is a pseudo-class and can still qualify an existing pseudo-element.
type PseudoElementValue<Portable, Browser> =
  | Portable
  | {
      readonly [Key in 'default' | Condition | ':-webkit-autofill']?: Key extends ':-webkit-autofill'
        ? PseudoElementValue<Browser, Browser>
        : PseudoElementValue<Portable, Browser>;
    };
type ExtraStyleBranches<Portable, Browser, ExtraCondition extends string> = {
  readonly [Key in ExtraCondition]?: PseudoElementValue<Portable, Browser>;
} & {
  readonly [Key in WebOnlyCondition]?: Key extends WebOnlyPseudoElement
    ? PseudoElementValue<Browser, Browser>
    : ConditionalStyleValue<Browser, Browser, ExtraCondition>;
};
type ConditionalStyleValue<Portable, Browser, ExtraCondition extends string> =
  | Portable
  | (ConditionalBranches<Portable, Condition, ExtraStyleBranches<Portable, Browser, ExtraCondition>> &
      ExtraStyleBranches<Portable, Browser, ExtraCondition>);
type StyleProperties<WebOnly extends WebOnlyCondition | false> = {
  readonly [Key in keyof CSSProperties | keyof BrowserCSSProperties]?: WebOnly extends WebOnlyPseudoElement
    ? PseudoElementValue<BrowserValue<Key>, BrowserValue<Key>>
    : ConditionalStyleValue<
        WebOnly extends false ? PortableValue<Key> : BrowserValue<Key>,
        BrowserValue<Key>,
        PropertyPseudoElement<Key>
      >;
};
type PseudoElementStyle<Selector extends PortablePseudoElement> = {
  readonly [Key in keyof CSSProperties as Selector extends '::marker'
    ? Key extends MarkerProperty
      ? Key
      : never
    : Selector extends '::placeholder'
      ? Key extends 'color' | 'opacity'
        ? Key
        : never
      : Key]?: PseudoElementValue<PortableValue<Key>, PortableValue<Key>>;
};
export type Styles = StyleProperties<false> & { readonly [Key in WebOnlyCondition]?: StyleProperties<Key> } & {
  readonly [Selector in PortablePseudoElement]?: PseudoElementStyle<Selector>;
};

// Check property and condition keys; content literals additionally validate item boundaries.
type CheckedPseudoElementValue<Value, Portable, Browser> = Value extends Portable
  ? Value
  : Value extends object
    ? {
        readonly [Key in keyof Value]: Key extends ':-webkit-autofill'
          ? CheckedPseudoElementValue<Value[Key], Browser, Browser>
          : Key extends CheckedCondition<Key, true>
            ? CheckedPseudoElementValue<Value[Key], Portable, Browser>
            : never;
      }
    : never;
// Skip the template index checks only for the exact public annotation. A refinement
// can supply a narrower nested object whose literal condition names still need checking.
type IsExact<Left, Right> = (<T>() => T extends Left ? 1 : 2) extends <T>() => T extends Right ? 1 : 2 ? true : false;
type IsDeclaredConditional<Value, Portable> = Value extends { readonly default?: infer Default }
  ? IsExact<Value, ConditionalBranches<Extract<Default, Portable>, Condition, {}>>
  : false;
type CheckedStyleValue<Value, Portable, Browser, ExtraCondition extends string> = Value extends Portable
  ? Value
  : IsDeclaredConditional<Value, Portable> extends true
    ? Value
    : Value extends object
      ? {
          readonly [Key in keyof Value]: Key extends WebOnlyCondition
            ? Key extends WebOnlyPseudoElement
              ? CheckedPseudoElementValue<Value[Key], Browser, Browser>
              : CheckedStyleValue<Value[Key], Browser, Browser, ExtraCondition>
            : Key extends ExtraCondition
              ? CheckedPseudoElementValue<Value[Key], Portable, Browser>
              : Key extends CheckedCondition<Key, true>
                ? CheckedStyleValue<Value[Key], Portable, Browser, ExtraCondition>
                : never;
        }
      : never;
type CheckedPseudoElementStyle<S, Selector extends PortablePseudoElement> = {
  readonly [Key in keyof S]: Key extends keyof PseudoElementStyle<Selector>
    ? CheckedPseudoElementValue<
        Key extends 'content' ? CheckedContentValue<S[Key], false> : S[Key],
        PortableValue<Key>,
        PortableValue<Key>
      >
    : never;
};
type CheckedStyle<S, WebOnly extends WebOnlyCondition | false> = {
  readonly [Key in keyof S]: Key extends WebOnlyCondition
    ? WebOnly extends false
      ? CheckedStyle<S[Key], Key>
      : never
    : Key extends PortablePseudoElement
      ? WebOnly extends false
        ? CheckedPseudoElementStyle<S[Key], Key>
        : never
      : Key extends keyof CSSProperties | keyof BrowserCSSProperties
        ? WebOnly extends WebOnlyPseudoElement
          ? CheckedPseudoElementValue<S[Key], BrowserValue<Key>, BrowserValue<Key>>
          : CheckedStyleValue<
              WebOnly extends false ? (Key extends 'content' ? CheckedContentValue<S[Key], true> : S[Key]) : S[Key],
              WebOnly extends false ? PortableValue<Key> : BrowserValue<Key>,
              BrowserValue<Key>,
              PropertyPseudoElement<Key>
            >
        : never;
};
// Failed inference can fall back to the complete Styles constraint. Its keys and
// values are already checked by create's constraint; recursively validating it
// again would expand every conditional value while reporting a simple error.
type CheckedNamespaceStyle<S> = [keyof Styles, keyof S, Styles] extends [keyof S, keyof Styles, S]
  ? S
  : CheckedStyle<S, false>;
type CheckedNamespace<S> = S extends (...args: infer Args) => infer Style
  ? (...args: Args) => CheckedNamespaceStyle<Style>
  : CheckedNamespaceStyle<S>;
type CheckedNamespaces<S> = {
  readonly [Key in keyof S]: CheckedNamespace<S[Key]>;
};
type InvalidNamespaceKeys<S> = {
  [Key in keyof S]-?: S[Key] extends CheckedNamespace<S[Key]> ? never : Key;
}[keyof S];
type ValueLeaves<T> = T extends string | number | null | undefined
  ? T
  : T extends () => infer Value
    ? Value extends StyleXVar<infer Scalar>
      ? Scalar
      : Value
    : T extends object
      ? ValueLeaves<T[keyof T]>
      : never;
// Selector blocks contribute their properties to the composed style's value types.
type StyleEntry<Property extends PropertyKey, Value> = { property: Property; value: Value };
type EntryProperty<Entry> = Entry extends StyleEntry<infer Property, unknown> ? Property : never;
type EntryValue<Entry> = Entry extends StyleEntry<PropertyKey, infer Value> ? ValueLeaves<Value> : never;
type PropertyEntries<S> = S extends unknown ? { [Key in keyof S]-?: StyleEntry<Key, S[Key]> }[keyof S] : never;
type StyleEntries<S> = {
  [Key in keyof S]-?: Key extends SelectorBlock ? PropertyEntries<S[Key]> : StyleEntry<Key, S[Key]>;
}[keyof S];
export type MapNamespace<S> = S extends unknown
  ? BrowserMapNamespace<
      Extract<keyof S, SelectorBlock> extends never
        ? { readonly [Key in keyof S]: ValueLeaves<S[Key]> }
        : { readonly [Entry in StyleEntries<S> as EntryProperty<Entry>]: EntryValue<Entry> }
    >
  : never;
export type MapNamespaces<S> = {
  readonly [Key in keyof S]: S[Key] extends (...args: infer Args) => infer Style
    ? (...args: Args) => Readonly<[MapNamespace<Style>, InlineStyles]>
    : MapNamespace<S[Key]>;
};

// Check namespaces separately to preserve contextual return types without expanding the full style constraint.
export declare function create<const S extends Record<string, Styles | ((...args: any[]) => Styles)>>(
  styles: S & (InvalidNamespaceKeys<S> extends never ? unknown : CheckedNamespaces<S>),
): MapNamespaces<S>;

declare const animationName: unique symbol;
export type AnimationName = string & { readonly [animationName]: true };
type KeyframeProperty =
  | Exclude<LengthProperties, 'outlineWidth' | 'outlineOffset' | `border${string}Radius`>
  | LengthShorthands
  | 'aspectRatio'
  | 'flex'
  | 'flexGrow'
  | 'flexShrink'
  | 'grid'
  | 'gridTemplate'
  | 'gridTemplateRows'
  | 'gridTemplateColumns'
  | 'borderSpacing'
  | 'border'
  | 'borderInline'
  | 'borderBlock'
  | 'borderTop'
  | 'borderRight'
  | 'borderBottom'
  | 'borderLeft'
  | 'borderInlineStart'
  | 'borderInlineEnd'
  | 'borderBlockStart'
  | 'borderBlockEnd'
  | 'borderWidth'
  | 'borderInlineWidth'
  | 'borderBlockWidth'
  | 'borderColor'
  | 'backgroundColor'
  | 'opacity'
  | 'transform'
  | 'transformOrigin'
  | 'translate'
  | 'rotate'
  | 'scale'
  | 'animationTimingFunction';
export type KeyframeStyle = Pick<CSSProperties, KeyframeProperty>;
export type Keyframes = Readonly<Record<string, KeyframeStyle>>;
export declare function keyframes(frames: Keyframes): AnimationName;

type TokenValue = string | number;
type TokenInput = TokenValue | (() => TokenValue);
type TokenCondition = Exclude<Condition, `:${string}`> | SelectorCondition<StateAtom>;
type Tokens = Readonly<Record<string, ConditionalValue<TokenInput, TokenCondition>>>;
type CheckedToken<Value> = Value extends TokenInput
  ? Value
  : Value extends object
    ? {
        readonly [Key in keyof Value]: Key extends CheckedCondition<Key, false> ? CheckedToken<Value[Key]> : never;
      }
    : never;
type CheckedTokens<T> = { readonly [Key in keyof T]: CheckedToken<T[Key]> };
// Keep the inferred token shapes when all keys pass, as create does for style namespaces.
type TokenCheck<T> = [T] extends [CheckedTokens<T>] ? unknown : CheckedTokens<T>;
export declare function defineVars<const T extends Tokens>(
  tokens: T & TokenCheck<T>,
): VarGroup<{
  readonly [Key in keyof T]: ValueLeaves<T[Key]>;
}>;
export declare function createTheme<Vars extends VarGroup<{}>, const T extends Tokens>(
  baseTokens: Vars,
  overrides: T & TokenCheck<T> & Record<Exclude<keyof T, keyof Vars>, never>,
): Theme<Vars>;
export declare function defineConsts<const T extends Record<string, TokenValue>>(tokens: T): T;

type StyleArgument = StyleXArray<
  CompiledStyles | Readonly<[CompiledStyles, InlineStyles]> | boolean | null | undefined
>;
export interface StyleXProps {
  readonly 'data-style-src'?: string;
  readonly style?: Readonly<Record<string, string | number>> & StyleXElementStyle;
}
export interface StyleXAttrs {
  readonly 'data-style-src'?: string;
  /** Opaque across targets. Web emits CSS text and native emits an Element style object. */
  readonly style?: StyleXElementStyle;
}
export declare function props(...styles: ReadonlyArray<StyleArgument>): StyleXProps;
export declare function attrs(...styles: ReadonlyArray<StyleArgument>): StyleXAttrs;

export interface StyleXModule {
  readonly create: typeof create;
  readonly keyframes: typeof keyframes;
  readonly defineVars: typeof defineVars;
  readonly createTheme: typeof createTheme;
  readonly defineConsts: typeof defineConsts;
  readonly props: typeof props;
  readonly attrs: typeof attrs;
}
declare const stylex: StyleXModule;
export default stylex;
