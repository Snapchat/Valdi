import type { OctaneNode } from 'octane';
import type { ViewFactory } from 'valdi_tsx/src/ViewFactory';
import type { ValdiOctaneElement } from './Intrinsics/jsx-runtime';
import type { FocusGroupAttributes } from './FocusGroupAttributes';
import type {
  ElementBeforeInputEvent,
  ElementEvent,
  ElementFocusAttributes,
  ElementInputEvent,
  ElementInteractionAttributes,
  ElementTimedEvent,
  ElementSubmitEvent,
  ElementAnimationEvent,
  ElementToggleEvent,
  ElementTransitionEvent,
  TextSelectionMenuAction,
  TextSelectionMenuActionEvent,
} from './ElementEvents';
import type {
  CheckboxElementHandle,
  ButtonElementHandle,
  DateInputElementHandle,
  FormElementHandle,
  HiddenInputElementHandle,
  NumberInputElementHandle,
  RadioElementHandle,
  FocusableElementHandle,
  ImageElementHandle,
  InputElementHandle,
  RenderedElementHandle,
  ScrollableElementHandle,
  SelectElementHandle,
  TextAreaElementHandle,
  VideoElementHandle,
  ElementHandleRef,
} from './ElementHandle';
import type {
  SVGClipPathElement,
  SVGCircleElement,
  SVGEllipseElement,
  SVGColorMatrixElement,
  SVGCompositeElement,
  SVGElement,
  SVGFilterElement,
  SVGFloodElement,
  SVGLinearGradientElement,
  SVGMaskElement,
  SVGPathElement,
  SVGRadialGradientElement,
  SVGResourceElement,
  SVGStopElement,
} from './SVGTemplateElements';

/**
 * Portable Element API declarations. Declaration availability
 * does not imply identical support on every host.
 */
export type ElementTag = keyof ElementIntrinsicElements;
export type ElementChild = ValdiOctaneElement | string | number | boolean | null | undefined | readonly ElementChild[];
export type ElementNodeChild = ValdiOctaneElement | boolean | null | undefined | readonly ElementNodeChild[];
export type ElementTextChild = string | number | boolean | null | undefined | readonly ElementTextChild[];

type ElementEnvironmentName = `--${string}` | `safe-area-inset-${'top' | 'right' | 'bottom' | 'left'}`;
/** Native substitutes these references before validating the consuming style property. */
export type ElementStyleReference =
  | `var(--${string})`
  | `env(${ElementEnvironmentName})`
  | `env(${ElementEnvironmentName},${string})`;

export type ElementDisplay = 'flex' | 'grid' | 'inline' | 'inline-flex' | 'contents' | 'none';
type ElementAnchorReference = `--${string}` | ElementStyleReference;
export type ElementPosition = 'relative' | 'absolute' | 'sticky';
export type ElementDirection = 'ltr' | 'rtl';
export type ElementWritingDirection = ElementDirection | 'auto';
export type ElementFlexDirection = 'row' | 'row-reverse' | 'column' | 'column-reverse';
export type ElementFlexWrap = 'nowrap' | 'wrap' | 'wrap-reverse';
export type ElementRatio = `${number}` | `${number} / ${number}` | `${number}/${number}`;
/** With auto, images use their intrinsic ratio when available and the authored ratio otherwise. */
export type ElementAspectRatio = number | 'auto' | ElementRatio | `auto ${ElementRatio}` | `${ElementRatio} auto`;
export type ElementAlignment =
  | 'auto'
  | 'start'
  | 'end'
  | 'center'
  | 'stretch'
  | 'baseline'
  | 'space-between'
  | 'space-around'
  | 'space-evenly';
export type ElementContentPosition = 'start' | 'end' | 'flex-start' | 'flex-end' | 'center';
export type ElementContentDistribution = 'space-between' | 'space-around' | 'space-evenly' | 'stretch';
export type ElementJustifyContent = 'normal' | ElementContentPosition | ElementContentDistribution;
export type ElementAlignItems = 'normal' | 'stretch' | 'baseline' | ElementContentPosition;
export type ElementAlignSelf = 'auto' | 'anchor-center' | ElementAlignItems;
export type ElementAlignContent = ElementJustifyContent | 'baseline';
export type ElementJustifyItems = ElementAlignItems | 'left' | 'right';
export type ElementJustifySelf = 'auto' | 'anchor-center' | ElementAlignItems | 'left' | 'right';
type FlexFlowDirection = ElementFlexDirection | ElementStyleReference;
type FlexFlowWrap = ElementFlexWrap | ElementStyleReference;

export type ElementFlexFlow =
  | ElementFlexDirection
  | ElementFlexWrap
  | `${FlexFlowDirection} ${FlexFlowWrap}`
  | `${FlexFlowWrap} ${FlexFlowDirection}`;
export type ElementPlaceItems = ElementAlignItems | `${ElementAlignItems} ${ElementJustifyItems}`;
export type ElementPlaceSelf = ElementAlignSelf | `${ElementAlignSelf} ${ElementJustifySelf}`;
export type ElementPlaceContent = ElementAlignContent | `${ElementAlignContent} ${ElementJustifyContent}`;
export type ElementBoxSizing = 'content-box' | 'border-box';
export type ElementWhiteSpace = 'normal' | 'nowrap' | 'pre' | 'pre-wrap' | 'pre-line' | 'break-spaces' | 'inherit';
export type ElementFontStyle = 'normal' | 'italic' | 'inherit';
export type ElementFontVariantNumeric = 'normal' | 'tabular-nums' | 'inherit';
export type ElementTextDecorationLine = 'none' | 'underline' | 'line-through' | 'inherit';
export const enum ElementTextTransform {
  None = 'none',
  Uppercase = 'uppercase',
  Lowercase = 'lowercase',
  Capitalize = 'capitalize',
}
export const enum ElementTextDecorationSkipInk {
  Auto = 'auto',
  None = 'none',
}
export type ElementTextAlign = 'start' | 'end' | 'left' | 'right' | 'center' | 'justify' | 'inherit';
export type ElementOverflow = 'visible' | 'hidden' | 'auto' | 'clip';
export type ElementOverflowPair = ElementOverflow | `${ElementOverflow} ${ElementOverflow}`;
export type ElementObjectFit = 'fill' | 'contain' | 'cover' | 'none';
export type ElementTextOverflow = 'clip' | 'ellipsis' | 'inherit';
export type ElementOverflowWrap = 'normal' | 'break-word' | 'anywhere' | 'inherit';
/** CSS numeric weight in [1, 1000]; preserved until platform font matching. */
export type ElementFontWeight = number | `${number}` | 'normal' | 'bold' | 'inherit' | ElementStyleReference;
export type ElementSolidBorderStyle = 'none' | 'hidden' | 'solid' | ElementStyleReference;
export type ElementOutlineStyle = 'none' | 'solid';
/** A numeric width in CSS pixels, or a CSS width/style/color shorthand. Width alone leaves the style as none. */
export type ElementBorderShorthand = number | string;
export type ElementBorderStyle = 'none' | 'hidden' | 'solid' | 'dashed' | 'dotted';
export type ElementTextDecorationStyle = 'solid' | 'dashed' | 'dotted' | 'inherit';
export type ElementTextUnderlinePosition = 'auto' | 'from-font' | 'inherit';
export type ElementVerticalAlign =
  | 'baseline'
  | 'sub'
  | 'super'
  | 'text-top'
  | 'text-bottom'
  | 'middle'
  | 'top'
  | 'bottom'
  | 'inherit'
  | ElementLength;
export type ElementOverscrollBehavior = 'auto' | 'contain' | 'none';
export type ElementOverscrollBehaviorPair =
  | ElementOverscrollBehavior
  | `${ElementOverscrollBehavior} ${ElementOverscrollBehavior}`;
export type ElementCursor =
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
export type ElementUserSelect = 'auto' | 'text' | 'none' | 'all';
export type ElementLineClamp = number | `${number}` | `${number} no-ellipsis` | 'none';
/** Numbers are logical CSS pixels; strings support px, pt, em, rem, ch, lh and property-specific percentages/keywords. */
export type ElementLength = number | string;

/** Custom-property tokens include numeric values emitted by StyleX dynamic styles. */
export interface ElementColorProperties {
  /** CSS color, including currentColor, light-dark(), and variable-length color-mix() in srgb or oklab. */
  color?: string;
  /** Inherited. `light dark` follows the root's existing host-provided appearance. */
  colorScheme?: 'light' | 'dark' | 'light dark' | 'inherit' | ElementStyleReference;
  [name: `--${string}`]: string | number | undefined;
}

export enum ElementMixBlendMode {
  Normal = 'normal',
  Multiply = 'multiply',
  Screen = 'screen',
  Overlay = 'overlay',
  Darken = 'darken',
  Lighten = 'lighten',
  ColorDodge = 'color-dodge',
  ColorBurn = 'color-burn',
  HardLight = 'hard-light',
  SoftLight = 'soft-light',
  Difference = 'difference',
  Exclusion = 'exclusion',
  Hue = 'hue',
  Saturation = 'saturation',
  Color = 'color',
  Luminosity = 'luminosity',
  PlusLighter = 'plus-lighter',
}

export const enum ElementContainerType {
  Normal = 'normal',
  InlineSize = 'inline-size',
  Size = 'size',
}

export enum ElementIsolation {
  Auto = 'auto',
  Isolate = 'isolate',
}

export type WithStyleReferences<T> = { [K in keyof T]: T[K] | ElementStyleReference };

interface ElementStyleProperties extends ElementColorProperties {
  display?: ElementDisplay;
  /** Existing native spelling; the reference API declares dir on the element. */
  direction?: ElementDirection;
  /** Defaults to relative. Sticky boxes follow the nearest Element scroll container on either axis. */
  position?: ElementPosition;
  /** A comma-separated list of dashed names for this element's layout box, or none. */
  anchorName?: 'none' | ElementAnchorReference;
  /** A name list or all scopes those names to this subtree. */
  anchorScope?: 'none' | 'all' | ElementAnchorReference;
  /** On native, selects the geometry source for an open popover. */
  positionAnchor?: 'auto' | ElementAnchorReference;
  /** Placement relative to the popover's selected anchor. */
  positionArea?: string;
  /** Comma-separated flip-block / flip-inline combinations. */
  positionTryFallbacks?: string;
  positionVisibility?: 'always' | 'anchors-visible';
  boxSizing?: ElementBoxSizing;
  containerType?: `${ElementContainerType}`;
  zIndex?: number | 'auto';
  flexDirection?: ElementFlexDirection;
  flexWrap?: ElementFlexWrap;
  flexFlow?: ElementFlexFlow;
  flexGrow?: number;
  flexShrink?: number;
  flexBasis?: ElementLength;
  flex?: number | string;
  alignItems?: ElementAlignItems;
  alignSelf?: ElementAlignSelf;
  alignContent?: ElementAlignContent;
  justifyContent?: ElementJustifyContent;
  justifyItems?: ElementJustifyItems;
  justifySelf?: ElementJustifySelf;
  placeItems?: ElementPlaceItems;
  placeSelf?: ElementPlaceSelf;
  placeContent?: ElementPlaceContent;
  width?: ElementLength;
  height?: ElementLength;
  minWidth?: ElementLength;
  minHeight?: ElementLength;
  maxWidth?: ElementLength;
  maxHeight?: ElementLength;
  /** Logical size aliases use horizontal writing mode; logical declarations override physical ones. */
  inlineSize?: ElementLength;
  blockSize?: ElementLength;
  minInlineSize?: ElementLength;
  minBlockSize?: ElementLength;
  maxInlineSize?: ElementLength;
  maxBlockSize?: ElementLength;
  aspectRatio?: ElementAspectRatio;
  margin?: ElementLength;
  marginTop?: ElementLength;
  marginRight?: ElementLength;
  marginBottom?: ElementLength;
  marginLeft?: ElementLength;
  marginInline?: ElementLength;
  marginInlineStart?: ElementLength;
  marginInlineEnd?: ElementLength;
  marginBlock?: ElementLength;
  marginBlockStart?: ElementLength;
  marginBlockEnd?: ElementLength;
  padding?: ElementLength;
  paddingTop?: ElementLength;
  paddingRight?: ElementLength;
  paddingBottom?: ElementLength;
  paddingLeft?: ElementLength;
  paddingInline?: ElementLength;
  paddingInlineStart?: ElementLength;
  paddingInlineEnd?: ElementLength;
  paddingBlock?: ElementLength;
  paddingBlockStart?: ElementLength;
  paddingBlockEnd?: ElementLength;
  gap?: ElementLength;
  rowGap?: ElementLength;
  columnGap?: ElementLength;
  top?: ElementLength;
  right?: ElementLength;
  bottom?: ElementLength;
  left?: ElementLength;
  inset?: ElementLength;
  insetInline?: ElementLength;
  insetInlineStart?: ElementLength;
  insetInlineEnd?: ElementLength;
  insetBlock?: ElementLength;
  insetBlockStart?: ElementLength;
  insetBlockEnd?: ElementLength;
  gridTemplateRows?: ElementLength;
  gridTemplateColumns?: ElementLength;
  gridAutoRows?: ElementLength;
  gridAutoColumns?: ElementLength;
  gridAutoFlow?: string;
  grid?: string;
  gridTemplate?: string;
  gridArea?: number | string;
  gridRow?: number | string;
  gridColumn?: number | string;
  gridRowStart?: number | string;
  gridRowEnd?: number | string;
  gridColumnStart?: number | string;
  gridColumnEnd?: number | string;
  backgroundColor?: string;
  /** One linear, radial, or conic gradient on native. URL images and multiple layers are web-only. */
  backgroundImage?: string;
  backgroundPosition?: ElementLength;
  backgroundRepeat?:
    | 'repeat'
    | 'no-repeat'
    | 'repeat-x'
    | 'repeat-y'
    | 'space'
    | 'round'
    | `${'repeat' | 'no-repeat' | 'space' | 'round'} ${'repeat' | 'no-repeat' | 'space' | 'round'}`;
  backgroundSize?: ElementLength;
  backgroundOrigin?: 'border-box' | 'padding-box' | 'content-box';
  background?: string;
  /** Native text clipping uses one text flow on this element or a direct child. */
  backgroundClip?: 'border-box' | 'padding-box' | 'content-box' | 'text';
  opacity?: number;
  /** Ordered CSS filters on the composed subtree. */
  filter?: string;
  /** Filters the already-painted backdrop inside this element's border box. */
  backdropFilter?: string;
  mixBlendMode?: `${ElementMixBlendMode}`;
  isolation?: `${ElementIsolation}`;
  border?: ElementBorderShorthand;
  borderInline?: ElementBorderShorthand;
  borderInlineColor?: string;
  borderInlineStyle?: ElementSolidBorderStyle;
  borderBlock?: ElementBorderShorthand;
  borderBlockColor?: string;
  borderBlockStyle?: ElementSolidBorderStyle;
  borderTop?: ElementBorderShorthand;
  borderTopColor?: string;
  borderTopStyle?: ElementSolidBorderStyle;
  borderRight?: ElementBorderShorthand;
  borderRightColor?: string;
  borderRightStyle?: ElementSolidBorderStyle;
  borderBottom?: ElementBorderShorthand;
  borderBottomColor?: string;
  borderBottomStyle?: ElementSolidBorderStyle;
  borderLeft?: ElementBorderShorthand;
  borderLeftColor?: string;
  borderLeftStyle?: ElementSolidBorderStyle;
  borderInlineStart?: ElementBorderShorthand;
  borderInlineStartColor?: string;
  borderInlineStartStyle?: ElementSolidBorderStyle;
  borderInlineEnd?: ElementBorderShorthand;
  borderInlineEndColor?: string;
  borderInlineEndStyle?: ElementSolidBorderStyle;
  borderBlockStart?: ElementBorderShorthand;
  borderBlockStartColor?: string;
  borderBlockStartStyle?: ElementSolidBorderStyle;
  borderBlockEnd?: ElementBorderShorthand;
  borderBlockEndColor?: string;
  borderBlockEndStyle?: ElementSolidBorderStyle;
  outline?: ElementBorderShorthand;
  outlineWidth?: ElementLength;
  outlineColor?: string;
  outlineStyle?: ElementOutlineStyle;
  outlineOffset?: ElementLength;
  borderStyle?: ElementBorderStyle;
  borderWidth?: ElementLength;
  borderTopWidth?: ElementLength;
  borderRightWidth?: ElementLength;
  borderBottomWidth?: ElementLength;
  borderLeftWidth?: ElementLength;
  borderInlineWidth?: ElementLength;
  borderInlineStartWidth?: ElementLength;
  borderInlineEndWidth?: ElementLength;
  borderBlockWidth?: ElementLength;
  borderBlockStartWidth?: ElementLength;
  borderBlockEndWidth?: ElementLength;
  borderColor?: string;
  borderRadius?: ElementLength;
  borderTopLeftRadius?: ElementLength;
  borderTopRightRadius?: ElementLength;
  borderBottomRightRadius?: ElementLength;
  borderBottomLeftRadius?: ElementLength;
  borderStartStartRadius?: ElementLength;
  borderStartEndRadius?: ElementLength;
  borderEndStartRadius?: ElementLength;
  borderEndEndRadius?: ElementLength;
  boxShadow?: string;
  clipPath?: string;
  /** One local SVG mask or nonrepeating linear, radial, or conic gradient, with an optional mask mode. */
  mask?: string;
  maskImage?: string;
  /** Native text clipping uses one text flow, on this element or a direct child. */
  maskClip?: 'border-box' | 'padding-box' | 'content-box' | 'text';
  /** Native text clipping uses one text flow, on this element or a direct child. */
  WebkitMaskClip?: 'border-box' | 'padding-box' | 'content-box' | 'text';
  maskMode?: 'match-source' | 'alpha' | 'luminance';
  overflow?: ElementOverflowPair;
  overflowX?: ElementOverflow;
  overflowY?: ElementOverflow;
  /** Nonnegative length expanding the padding-box clip edge. No percentages. */
  overflowClipMargin?: ElementLength;
  /** Web only. The browser controls programmatic scrolling. */
  scrollBehavior?: 'auto' | 'smooth';
  /** Thin scrollbars are web-only. Native uses its normal indicator width. */
  scrollbarWidth?: 'auto' | 'thin' | 'none';
  scrollMargin?: ElementLength;
  scrollMarginTop?: ElementLength;
  scrollMarginRight?: ElementLength;
  scrollMarginBottom?: ElementLength;
  scrollMarginLeft?: ElementLength;
  scrollMarginInline?: ElementLength;
  scrollMarginBlock?: ElementLength;
  scrollMarginInlineStart?: ElementLength;
  scrollMarginInlineEnd?: ElementLength;
  scrollMarginBlockStart?: ElementLength;
  scrollMarginBlockEnd?: ElementLength;
  scrollPadding?: ElementLength;
  scrollPaddingTop?: ElementLength;
  scrollPaddingRight?: ElementLength;
  scrollPaddingBottom?: ElementLength;
  scrollPaddingLeft?: ElementLength;
  scrollPaddingInline?: ElementLength;
  scrollPaddingBlock?: ElementLength;
  scrollPaddingInlineStart?: ElementLength;
  scrollPaddingInlineEnd?: ElementLength;
  scrollPaddingBlockStart?: ElementLength;
  scrollPaddingBlockEnd?: ElementLength;
  scrollSnapType?: 'none' | 'x mandatory' | 'y mandatory' | 'x proximity' | 'y proximity';
  scrollSnapAlign?: 'none' | 'start' | 'center' | 'end';
  /** Inherited paint visibility. Native text applies this to whole flows, not nested formatting spans. */
  visibility?: 'hidden' | 'visible';
  cursor?: ElementCursor | 'inherit';
  transform?: string;
  /** Defaults to flat. Native preserve-3d groups are transparent layout containers. */
  transformStyle?: 'flat' | 'preserve-3d';
  /** CSS perspective on children. Defaults to none. */
  perspective?: ElementLength | 'none';
  /** Origin in the parent's border box; defaults to 50% 50%. */
  perspectiveOrigin?: ElementLength;
  translate?: ElementLength;
  rotate?: string;
  scale?: number | string;
  transformOrigin?: ElementLength;
  /** Hides back-facing flattened contents and hit targets. Omit to restore two-sided rendering. */
  backfaceVisibility?: 'hidden';
  /** Runs a named StyleX keyframe animation. Native supports one name per element. */
  animationName?: string;
  /** CSS time values, including units such as ms or s. */
  animationDuration?: string;
  animationDelay?: string;
  animationTimingFunction?: string;
  animationIterationCount?: number | string;
  animationDirection?: string;
  animationFillMode?: string;
  animationPlayState?: string;
  /** CSS transition shorthand. Native animates changes to supported properties. */
  transition?: string;
  transitionProperty?: string;
  /** CSS time values, including units such as ms or s. */
  transitionDuration?: string;
  transitionDelay?: string;
  transitionTimingFunction?: string;
  objectFit?: ElementObjectFit;
  objectPosition?: string;
  font?: 'inherit';
  /** Nonnegative length or percentage. Percent/em/ch/lh use the parent font; rem uses the document root (initially 16px). */
  fontSize?: ElementLength;
  /** CSS family list. Valdi selects the first available family; native glyph fallback remains platform-owned. */
  fontFamily?: string;
  fontWeight?: ElementFontWeight;
  fontStyle?: ElementFontStyle;
  fontVariantNumeric?: ElementFontVariantNumeric;
  textDecoration?: ElementTextDecorationLine;
  textDecorationLine?: ElementTextDecorationLine;
  textDecorationColor?: string;
  /** Native display text only; copying uses the displayed casing. */
  textTransform?: `${ElementTextTransform}` | 'inherit';
  /** Auto follows the native platform's underline behavior. */
  textDecorationSkipInk?: `${ElementTextDecorationSkipInk}` | 'inherit';
  textDecorationStyle?: ElementTextDecorationStyle;
  textDecorationThickness?: ElementLength;
  textUnderlineOffset?: ElementLength;
  textUnderlinePosition?: ElementTextUnderlinePosition;
  textShadow?: string;
  /** Inherited glyph fill. The initial value currentColor follows the element's color. */
  WebkitTextFillColor?: string;
  WebkitTextStrokeWidth?: ElementLength;
  WebkitTextStrokeColor?: string;
  /** Local inline or table-cell alignment; defaults to baseline. Positive lengths raise inline content; percentages use its line-height. */
  verticalAlign?: ElementVerticalAlign;
  whiteSpace?: ElementWhiteSpace;
  /** Nonnegative multiplier (number or unitless numeric string), or a length inherited at its computed size. */
  lineHeight?: ElementLength;
  textAlign?: ElementTextAlign;
  /** Logical length, including negative values. Computed where declared; percentages are unsupported. */
  letterSpacing?: ElementLength;
  textOverflow?: ElementTextOverflow;
  /** Inherited text-flow policy; native normal preserves platform wrapping. Only anywhere reduces min-content width. */
  overflowWrap?: ElementOverflowWrap;
}

/**
 * A plain object. On native, explicit longhands override shorthands regardless of property order.
 * Web styles retain their existing browser behavior.
 */
export interface ElementStyle extends WithStyleReferences<ElementStyleProperties> {
  // These properties accept only their declared values.
  /** Web-only browser control appearance; native Valdi does not implement this property. */
  appearance?: 'auto' | 'none' | 'textfield';
  overscrollBehavior?: ElementOverscrollBehaviorPair;
  overscrollBehaviorX?: ElementOverscrollBehavior;
  overscrollBehaviorY?: ElementOverscrollBehavior;
  pointerEvents?: 'auto' | 'none';
  readingFlow?: 'normal' | 'source-order';
  readingOrder?: number;
  boxDecorationBreak?: 'slice' | 'clone';
  userSelect?: ElementUserSelect;
  /** Local text-flow line limit. Positive integers ellipsize; no-ellipsis clips; none removes the limit. */
  lineClamp?: ElementLineClamp;
  /** Alias for lineClamp; an explicit lineClamp takes precedence. */
  WebkitLineClamp?: number | `${number}` | 'none';
}

export type ElementRole =
  | 'button'
  | 'img'
  | 'textbox'
  | 'heading'
  | 'link'
  | 'checkbox'
  | 'radio'
  | 'switch'
  | 'group'
  | 'radiogroup'
  | 'slider'
  | 'tablist'
  | 'tab'
  | 'tabpanel'
  | 'list'
  | 'listitem'
  | 'listbox'
  | 'option'
  | 'alert'
  | 'status'
  | 'region'
  | 'progressbar'
  | 'combobox'
  | 'menu'
  | 'menuitemradio'
  | 'separator'
  | 'grid'
  | 'row'
  | 'columnheader'
  | 'rowheader'
  | 'gridcell'
  | 'dialog'
  | 'tooltip'
  | 'application'
  | 'presentation'
  | 'none';

export type ElementAriaBoolean = boolean | 'true' | 'false';
export type ElementAriaCurrent = ElementAriaBoolean | 'page' | 'step' | 'location' | 'date' | 'time';

export interface ElementAccessibilityAttributes {
  role?: ElementRole;
  'aria-label'?: string;
  'aria-description'?: string;
  'aria-roledescription'?: string;
  'aria-keyshortcuts'?: string;
  /** Use false to announce changed content instead of the whole live region on native platforms. */
  'aria-atomic'?: ElementAriaBoolean;
  /** Whitespace-separated IDs of elements describing this element, in reading order. */
  'aria-describedby'?: string;
  'aria-invalid'?: ElementAriaBoolean | 'grammar' | 'spelling';
  'aria-required'?: ElementAriaBoolean;
  'aria-level'?: number;
  'aria-checked'?: ElementAriaBoolean;
  'aria-pressed'?: ElementAriaBoolean;
  'aria-disabled'?: ElementAriaBoolean;
  'aria-hidden'?: ElementAriaBoolean;
  'aria-live'?: 'off' | 'polite' | 'assertive';
  'aria-current'?: ElementAriaCurrent;
  'aria-selected'?: ElementAriaBoolean;
  'aria-controls'?: string;
  'aria-labelledby'?: string;
  'aria-multiselectable'?: ElementAriaBoolean;
  'aria-valuemin'?: number;
  'aria-valuemax'?: number;
  'aria-valuenow'?: number;
  'aria-valuetext'?: string;
  'aria-expanded'?: ElementAriaBoolean;
  'aria-haspopup'?: ElementAriaBoolean | 'menu' | 'listbox' | 'dialog';
  'aria-orientation'?: 'horizontal' | 'vertical';
  'aria-busy'?: ElementAriaBoolean;
  'aria-autocomplete'?: 'none' | 'inline' | 'list' | 'both';
  'aria-activedescendant'?: string;
}

export interface ElementCommonAttributes<Handle = RenderedElementHandle> extends FocusGroupAttributes {
  key?: unknown;
  id?: string;
  inert?: boolean;
  /** Web-only drag behavior; native Valdi does not implement HTML drag and drop. */
  draggable?: boolean;
  'data-style-src'?: string;
  dir?: ElementWritingDirection;
  'data-testid'?: string;
  /** Advisory text; an empty string suppresses inherited advisory text. */
  title?: string;
  /** The same stable logical handle delivered as event.currentTarget. */
  ref?: ElementHandleRef<Handle>;
  style?: ElementStyle;
  popover?: 'auto' | 'manual' | 'hint';
  autofocus?: boolean;
  /** Fires when a named CSS animation finishes. Descendant events can bubble on web. */
  onAnimationEnd?: (event: ElementAnimationEvent<Handle>) => void;
  /** Fires when a named CSS animation is cancelled before it finishes. */
  onAnimationCancel?: (event: ElementAnimationEvent<Handle>) => void;
  /** Fires once per completed CSS property. Native properties sharing a track finish together. */
  onTransitionEnd?: (event: ElementTransitionEvent<Handle>) => void;
  onBeforeToggle?: (event: ElementToggleEvent<Handle>) => void;
  onToggle?: (event: ElementToggleEvent<Handle>) => void;
}

export interface Element<Handle = RenderedElementHandle>
  extends ElementCommonAttributes<Handle>,
    ElementAccessibilityAttributes,
    ElementInteractionAttributes<Handle> {
  /** Composition follows Octane's opaque node contract; the renderer owns renderability. */
  children?: OctaneNode;
}

/** Focus requests still require an eligible target; tabIndex does not implement activation behavior. */
export interface FocusableElement<Handle extends FocusableElementHandle = FocusableElementHandle>
  extends Element<Handle>,
    ElementFocusAttributes<Handle> {
  /** Integer: zero follows tree order, negative permits programmatic focus, positive sorts before zero. */
  tabIndex?: number;
}

export type ElementKeyboardDismissMode = 'none' | 'on-drag' | 'touch-exit-below' | 'touch-exit-above';

export interface DivElement extends FocusableElement<ScrollableElementHandle> {
  'valdi-bouncesFromDragAtStart'?: boolean;
  'valdi-bouncesFromDragAtEnd'?: boolean;
  'valdi-bouncesVerticalWithSmallContent'?: boolean;
  'valdi-bouncesHorizontalWithSmallContent'?: boolean;
  onScroll?: (event: ElementEvent<ScrollableElementHandle>) => void;
  onScrollEnd?: (event: ElementEvent<ScrollableElementHandle>) => void;
  'valdi-onScrollDragStart'?: (event: ElementTimedEvent<ScrollableElementHandle>) => void;
  'valdi-onScrollDragEnd'?: (event: ElementTimedEvent<ScrollableElementHandle>) => void;
  'valdi-showsHorizontalScrollIndicator'?: boolean;
  'valdi-showsVerticalScrollIndicator'?: boolean;
  'valdi-keyboardDismissMode'?: ElementKeyboardDismissMode;
  /** Stop native scroll momentum on touch-down so the same touch can activate content. Defaults to false. */
  'valdi-stopScrollingOnTouch'?: boolean;
  'valdi-fadingEdgeLength'?: number;
  'valdi-fadingEdgeStart'?: boolean;
  'valdi-fadingEdgeEnd'?: boolean;
}

/** Client-side form: validates controls and notifies the application; never sends or navigates. */
export interface FormElement extends Omit<DivElement, 'ref'> {
  ref?: ElementHandleRef<FormElementHandle>;
  noValidate?: boolean;
  onSubmit?: (event: ElementSubmitEvent) => void;
}

export interface FormControlAttributes<Handle> {
  name?: string;
  /** Explicit form ID; otherwise the nearest ancestor form owns this control. */
  form?: string;
  disabled?: boolean;
  required?: boolean;
  /** A supplied callback owns error presentation and focus for this invalid control. */
  onInvalid?: (event: ElementEvent<Handle>) => void;
}

export interface SpanElement extends FocusableElement {
  'valdi-textSelectionMenuActions'?: readonly TextSelectionMenuAction[];
  'valdi-onTextSelectionMenuAction'?: (event: TextSelectionMenuActionEvent) => void;
}

export interface ImageStyle extends Omit<ElementStyle, 'objectFit'> {
  objectFit?: ElementObjectFit | 'scale-down' | ElementStyleReference;
}

export interface ImageElement extends Omit<FocusableElement<ImageElementHandle>, 'style'> {
  style?: ImageStyle;
  src?: string;
  alt?: string;
  loading?: 'lazy' | 'eager';
  /** Web-only image decoding hint. */
  decoding?: 'async' | 'sync' | 'auto';
  /** Web-only referrer policy for the image request. */
  referrerPolicy?: ReferrerPolicy;
  children?: never;
  onLoad?: (event: ElementEvent<ImageElementHandle>) => void;
  onError?: (event: ElementEvent<ImageElementHandle>) => void;
}

export interface VideoElement extends Omit<FocusableElement<VideoElementHandle>, 'ref'> {
  /** Keep other audio playing (default true). Omit unless supportsVideoAudioMixing() returns true. */
  'valdi-mixWithOthers'?: boolean;
  /** Stable logical playback handle; cleared when replaced or removed. */
  ref?: ElementHandleRef<VideoElementHandle>;
  src?: string;
  children?: never;
  onError?: (event: ElementEvent<VideoElementHandle>) => void;
  onLoadedMetadata?: (event: ElementEvent<VideoElementHandle>) => void;
  onPlaying?: (event: ElementEvent<VideoElementHandle>) => void;
  onEnded?: (event: ElementEvent<VideoElementHandle>) => void;
  onTimeUpdate?: (event: ElementEvent<VideoElementHandle>) => void;
}

export interface LineBreakElement extends ElementCommonAttributes {
  'aria-hidden'?: ElementAriaBoolean;
  children?: never;
}

export interface HorizontalRuleElement extends FocusableElement {
  children?: never;
}

export interface LabelElement extends FocusableElement {
  /** Associated control ID; an explicit association takes precedence over containment. */
  for?: string;
}

/** Custom names and values are interpreted by the host factory's bound attributes. */
export interface EmbedViewElement extends FocusableElement {
  viewFactory: ViewFactory;
  /** The host view must support child insertion and let Valdi position its children. */
  children?: ElementNodeChild;
  [attribute: `valdi-${string}`]: unknown;
}

export type ElementTextInputType = 'text' | 'search' | 'email' | 'url' | 'tel' | 'password';
export type ElementInputType = ElementTextInputType | 'checkbox' | 'radio' | 'number' | 'date' | 'hidden';
export type ElementInputMode = 'text' | 'tel' | 'url' | 'email' | 'numeric' | 'decimal';
export type ElementEnterKeyHint = 'enter' | 'done' | 'go' | 'next' | 'search' | 'send';
export type ElementAutoCapitalize = 'none' | 'sentences' | 'words' | 'characters' | 'off' | 'on';
export type ElementAutoComplete = 'off' | 'current-password' | 'email' | 'tel' | 'url';
export type ElementKeyboardAppearance = 'default' | 'light' | 'dark';

/** Select one ownership mode and retain it for the logical control's lifetime. */
export type ElementValueAttributes = { value: string; defaultValue?: never } | { value?: never; defaultValue?: string };

export interface TextControlStyle extends ElementStyle {
  fieldSizing?: 'fixed' | 'content';
  caretColor?: string;
}

export interface TextAreaStyle extends Omit<TextControlStyle, 'alignContent'> {
  alignContent?: 'normal' | 'start' | 'safe center' | 'safe end';
}

interface ElementKeyboardAttributes {
  inputMode?: ElementInputMode;
  enterKeyHint?: ElementEnterKeyHint;
  'valdi-nativeEnterKeyHint'?: 'join' | 'continue';
  'valdi-keyboardAppearance'?: ElementKeyboardAppearance;
  'valdi-signedDecimalKeyboard'?: boolean;
}

export interface TextControlElement<Handle extends InputElementHandle>
  extends Omit<FocusableElement<Handle>, 'style'>,
    FormControlAttributes<Handle>,
    ElementKeyboardAttributes {
  children?: never;
  placeholder?: string;
  maxLength?: number;
  minLength?: number | `${bigint}`;
  readOnly?: boolean;
  disabled?: boolean;
  autoCapitalize?: ElementAutoCapitalize;
  autoCorrect?: 'on' | 'off';
  spellCheck?: boolean;
  writingSuggestions?: boolean;
  autoComplete?: ElementAutoComplete;
  onInput?: (event: ElementInputEvent<Handle>) => void;
  onBeforeInput?: (event: ElementBeforeInputEvent<Handle>) => void;
  onChange?: (event: ElementEvent<Handle>) => void;
  onSelectionChange?: (event: ElementEvent<Handle>) => void;
  'valdi-onReturn'?: (event: ElementEvent<Handle>) => void;
}

export interface InputElementAttributes extends TextControlElement<InputElementHandle> {
  style?: TextControlStyle;
  type?: ElementTextInputType;
  /** Whole-value regular expression using the portable runtime's supported syntax. */
  pattern?: string;
}

export type TextInputElement = InputElementAttributes & ElementValueAttributes;

/** Select one checked-state ownership mode for the logical checkbox's lifetime. */
export type ElementCheckedAttributes =
  | { checked: boolean; defaultChecked?: never }
  | { checked?: never; defaultChecked?: boolean };

export interface CheckboxElementAttributes
  extends FocusableElement<CheckboxElementHandle>,
    FormControlAttributes<CheckboxElementHandle> {
  type: 'checkbox';
  children?: never;
  disabled?: boolean;
  value?: string;
  /** User toggles report the new checked state, without text-edit fields. */
  onInput?: (event: ElementEvent<CheckboxElementHandle>) => void;
  onChange?: (event: ElementEvent<CheckboxElementHandle>) => void;
}

export type CheckboxElement = CheckboxElementAttributes & ElementCheckedAttributes;

export interface RadioElementAttributes
  extends FocusableElement<RadioElementHandle>,
    FormControlAttributes<RadioElementHandle> {
  type: 'radio';
  children?: never;
  value?: string;
  onInput?: (event: ElementEvent<RadioElementHandle>) => void;
  onChange?: (event: ElementEvent<RadioElementHandle>) => void;
}

export type RadioElement = RadioElementAttributes & ElementCheckedAttributes;

export interface NumberInputElementAttributes
  extends FocusableElement<NumberInputElementHandle>,
    FormControlAttributes<NumberInputElementHandle>,
    ElementKeyboardAttributes {
  type: 'number';
  children?: never;
  style?: TextControlStyle;
  placeholder?: string;
  readOnly?: boolean;
  min?: number | `${number}`;
  max?: number | `${number}`;
  step?: number | `${number}` | 'any';
  'valdi-onReturn'?: (event: ElementEvent<NumberInputElementHandle>) => void;
  onInput?: (event: ElementEvent<NumberInputElementHandle>) => void;
  onChange?: (event: ElementEvent<NumberInputElementHandle>) => void;
}

export interface DateInputElementAttributes
  extends FocusableElement<DateInputElementHandle>,
    FormControlAttributes<DateInputElementHandle> {
  type: 'date';
  children?: never;
  readOnly?: boolean;
  /** Inclusive calendar-date bounds, in YYYY-MM-DD form. */
  min?: string;
  max?: string;
  step?: number | `${number}` | 'any';
  onInput?: (event: ElementEvent<DateInputElementHandle>) => void;
  onChange?: (event: ElementEvent<DateInputElementHandle>) => void;
}

export interface HiddenInputElementAttributes extends ElementCommonAttributes<HiddenInputElementHandle> {
  type: 'hidden';
  children?: never;
  name?: string;
  form?: string;
  disabled?: boolean;
}

export type NumberInputElement = NumberInputElementAttributes & ElementValueAttributes;
export type DateInputElement = DateInputElementAttributes & ElementValueAttributes;
export type HiddenInputElement = HiddenInputElementAttributes & ElementValueAttributes;
export type InputElement =
  | TextInputElement
  | CheckboxElement
  | RadioElement
  | NumberInputElement
  | DateInputElement
  | HiddenInputElement;

export interface TextAreaElementAttributes extends TextControlElement<TextAreaElementHandle> {
  style?: TextAreaStyle;
}

export type TextAreaElement = TextAreaElementAttributes & ElementValueAttributes;

export interface ButtonElement extends FocusableElement<ButtonElementHandle> {
  popoverTarget?: string;
  popoverTargetAction?: 'toggle' | 'show' | 'hide';
  /** Defaults to submit. Use button for actions that do not submit a form. */
  type?: 'button' | 'submit';
  disabled?: boolean;
  form?: string;
  formNoValidate?: boolean;
}

export interface SelectElementAttributes
  extends FocusableElement<SelectElementHandle>,
    FormControlAttributes<SelectElementHandle> {
  children?: ElementNodeChild;
  disabled?: boolean;
  /** Select events expose the selected value, without text-edit inputType/data fields. */
  onInput?: (event: ElementEvent<SelectElementHandle>) => void;
  onChange?: (event: ElementEvent<SelectElementHandle>) => void;
}

export type SelectElement = SelectElementAttributes & ElementValueAttributes;

/** Options are plain labels, without an independent style, interaction, or ref API. */
export interface OptionElement {
  key?: unknown;
  children?: ElementTextChild;
  value?: string;
  label?: string;
  disabled?: boolean;
}

export interface AnchorElement extends FocusableElement {
  href?: string;
  target?: '_self' | '_blank';
  /** A whitespace-separated, case-insensitive set of noopener/noreferrer tokens. */
  rel?: string;
}

export type ElementListStyleType = 'disc' | 'circle' | 'square' | 'decimal' | 'none';
export type ElementListStylePosition = 'outside' | 'inside';

export interface ListStyle extends ElementStyle {
  listStyleType?: ElementListStyleType;
  listStylePosition?: ElementListStylePosition;
}

export interface ListElement extends FocusableElement {
  style?: ListStyle;
}

export interface UnorderedListElement extends ListElement {
  /** Components/fragments may supply list items; the renderer owns structure validation. */
  children?: OctaneNode;
}

export interface OrderedListElement extends ListElement {
  children?: OctaneNode;
  /** First item number; zero and negative integers are valid. */
  start?: number;
}

type TableDisplay =
  | 'table'
  | 'table-header-group'
  | 'table-row-group'
  | 'table-footer-group'
  | 'table-row'
  | 'table-cell';

/** Table parts accept their own intrinsic display or none. */
export interface TablePartStyle<Display extends TableDisplay = TableDisplay> extends Omit<ElementStyle, 'display'> {
  display?: Display | 'none' | ElementStyleReference;
}

type TableSpacingLength = '0' | `${number}${'px' | 'pt' | 'em' | 'rem' | 'ch' | 'lh'}`;

export interface TableStyle extends TablePartStyle<'table'> {
  tableLayout?: 'auto' | 'fixed' | ElementStyleReference;
  borderCollapse?: 'separate' | 'collapse';
  borderSpacing?: number | TableSpacingLength | `${TableSpacingLength} ${TableSpacingLength}`;
  captionSide?: 'top' | 'bottom';
}

export interface TablePartElement<Display extends TableDisplay = TableDisplay> extends Omit<FocusableElement, 'style'> {
  style?: TablePartStyle<Display>;
}

export interface TableStructureElement<Display extends TableDisplay = TableDisplay> extends TablePartElement<Display> {
  /** Components/fragments may supply rows, sections, or cells. */
  children?: OctaneNode;
}

export interface TableElement extends TableStructureElement<'table'> {
  style?: TableStyle;
}

export interface TableCaptionStyle extends TablePartStyle {
  display?: 'none';
  captionSide?: 'top' | 'bottom';
}

export interface TableCaptionElement extends TablePartElement {
  style?: TableCaptionStyle;
}

export interface TableCellStyle extends TablePartStyle<'table-cell'> {
  verticalAlign?: 'baseline' | 'middle' | 'top' | 'bottom' | 'inherit' | ElementStyleReference;
}

export interface TableCellElement extends TablePartElement<'table-cell'> {
  style?: TableCellStyle;
  /** Integer in [0, 65534]; zero spans the remaining rows of the containing row group. */
  rowSpan?: number;
  /** Integer in [1, 1000], identifying the shared columns occupied by this cell. */
  colSpan?: number;
  headers?: string;
}

export interface TableHeaderCellElement extends TableCellElement {
  scope?: 'row' | 'col';
}

export interface ElementIntrinsicElements {
  form: FormElement;
  div: DivElement;
  article: DivElement;
  legend: FocusableElement;
  main: DivElement;
  header: DivElement;
  footer: DivElement;
  nav: DivElement;
  section: DivElement;
  aside: DivElement;
  blockquote: DivElement;
  span: SpanElement;
  sup: FocusableElement;
  sub: FocusableElement;
  strong: FocusableElement;
  em: FocusableElement;
  del: FocusableElement;
  ins: FocusableElement;
  mark: FocusableElement;
  kbd: FocusableElement;
  h1: FocusableElement;
  h2: FocusableElement;
  h3: FocusableElement;
  h4: FocusableElement;
  h5: FocusableElement;
  h6: FocusableElement;
  p: FocusableElement;
  code: FocusableElement;
  pre: FocusableElement;
  br: LineBreakElement;
  hr: HorizontalRuleElement;
  img: ImageElement;
  label: LabelElement;
  input: InputElement;
  textarea: TextAreaElement;
  button: ButtonElement;
  select: SelectElement;
  option: OptionElement;
  a: AnchorElement;
  ul: UnorderedListElement;
  ol: OrderedListElement;
  li: ListElement;
  'embed-view': EmbedViewElement;
  table: TableElement;
  caption: TableCaptionElement;
  thead: TableStructureElement<'table-header-group'>;
  tbody: TableStructureElement<'table-row-group'>;
  tfoot: TableStructureElement<'table-footer-group'>;
  tr: TableStructureElement<'table-row'>;
  th: TableHeaderCellElement;
  td: TableCellElement;
  video: VideoElement;
  svg: SVGElement;
  path: SVGPathElement;
  circle: SVGCircleElement;
  ellipse: SVGEllipseElement;
  defs: SVGResourceElement;
  linearGradient: SVGLinearGradientElement;
  radialGradient: SVGRadialGradientElement;
  mask: SVGMaskElement;
  clipPath: SVGClipPathElement;
  filter: SVGFilterElement;
  stop: SVGStopElement;
  feColorMatrix: SVGColorMatrixElement;
  feFlood: SVGFloodElement;
  feComposite: SVGCompositeElement;
}
