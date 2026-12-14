import type {
  Element,
  ElementNodeChild,
  ElementColorProperties,
  ElementStyle,
  ElementStyleReference,
  WithStyleReferences,
} from './ElementTemplateElements';

export type SVGCoordinateUnits = 'objectBoundingBox' | 'userSpaceOnUse';
export type SVGPreserveAspectRatio = 'none' | 'xMidYMid meet' | 'xMidYMid slice';
export type SVGStrokeLinecap = 'butt' | 'round' | 'square';
export type SVGStrokeLinejoin = 'miter' | 'round' | 'bevel';
export type SVGVectorEffect = 'none' | 'non-scaling-stroke';
export type SVGClipRule = 'nonzero' | 'evenodd';
export type SVGColorInterpolationFilters = 'linearRGB' | 'sRGB';
/** Unitless SVG coordinates, lengths, or percentages where the property permits them. */
export type SVGLength = number | string;
export type SVGOpacity = number | `${number}` | `${number}%`;

interface SVGPaintProperties extends ElementColorProperties {
  fill?: string;
  fillOpacity?: SVGOpacity;
  stroke?: string;
  strokeOpacity?: SVGOpacity;
  strokeWidth?: SVGLength;
  strokeLinecap?: SVGStrokeLinecap;
  strokeLinejoin?: SVGStrokeLinejoin;
  vectorEffect?: SVGVectorEffect;
  strokeDasharray?: number | string;
  strokeDashoffset?: SVGLength;
  clipRule?: SVGClipRule;
}

/** Inherited SVG paint; geometry belongs to the drawing element's attributes. */
export interface SVGPaintStyle extends WithStyleReferences<SVGPaintProperties> {}

export interface SVGStyle extends ElementStyle, SVGPaintStyle {}

/** Only the outer viewport participates in ordinary layout and interaction. */
export interface SVGElement extends Omit<Element, 'inert' | 'title'> {
  children?: ElementNodeChild;
  style?: SVGStyle;
  viewBox?: string;
  preserveAspectRatio?: SVGPreserveAspectRatio;
}

/** SVG resources have no independent view, interaction callbacks, or ref commands. */
export interface SVGResourceElement {
  key?: unknown;
  id?: string;
  style?: SVGPaintStyle;
  children?: ElementNodeChild;
}

export interface SVGPathElement extends SVGResourceElement {
  d?: string;
  pathLength?: number;
  children?: never;
}

export interface SVGCircleElement extends SVGResourceElement {
  cx?: SVGLength;
  cy?: SVGLength;
  r?: SVGLength;
  pathLength?: number;
  children?: never;
}

export interface SVGEllipseElement extends SVGResourceElement {
  cx?: SVGLength;
  cy?: SVGLength;
  rx?: SVGLength;
  ry?: SVGLength;
  pathLength?: number;
  children?: never;
}

export interface SVGLinearGradientElement extends SVGResourceElement {
  gradientUnits?: SVGCoordinateUnits;
  x1?: SVGLength;
  y1?: SVGLength;
  x2?: SVGLength;
  y2?: SVGLength;
}

export interface SVGRadialGradientElement extends SVGResourceElement {
  gradientUnits?: SVGCoordinateUnits;
  cx?: SVGLength;
  cy?: SVGLength;
  r?: SVGLength;
  fx?: SVGLength;
  fy?: SVGLength;
}

export interface SVGStopStyle extends SVGPaintStyle {
  stopColor?: string;
  stopOpacity?: SVGOpacity;
}

export interface SVGStopElement extends SVGResourceElement {
  style?: SVGStopStyle;
  offset?: number | `${number}` | `${number}%`;
  children?: never;
}

export interface SVGRegionElement extends SVGResourceElement {
  x?: SVGLength;
  y?: SVGLength;
  /** Resource coverage in SVG coordinates; not a CSS layout dimension. */
  width?: SVGLength;
  height?: SVGLength;
}

export interface SVGMaskStyle extends SVGPaintStyle {
  maskType?: 'alpha' | 'luminance';
}

export interface SVGMaskElement extends SVGRegionElement {
  style?: SVGMaskStyle;
  maskUnits?: SVGCoordinateUnits;
  maskContentUnits?: SVGCoordinateUnits;
}

export interface SVGClipPathElement extends SVGResourceElement {
  clipPathUnits?: SVGCoordinateUnits;
}

export interface SVGFilterStyle extends SVGPaintStyle {
  colorInterpolationFilters?: SVGColorInterpolationFilters;
}

export interface SVGFilterElement extends SVGRegionElement {
  style?: SVGFilterStyle;
}

export interface SVGColorMatrixElement extends SVGResourceElement {
  type?: 'matrix';
  /** Twenty numeric coefficients in SVG's four-by-five RGBA matrix order. */
  values?: string;
  children?: never;
}

export interface SVGFloodStyle extends SVGPaintStyle {
  floodColor?: string;
  floodOpacity?: SVGOpacity | ElementStyleReference;
}

export interface SVGFloodElement extends SVGResourceElement {
  style?: SVGFloodStyle;
  children?: never;
}

export interface SVGCompositeElement extends SVGResourceElement {
  operator?: 'in';
  in2?: 'SourceAlpha';
  children?: never;
}
