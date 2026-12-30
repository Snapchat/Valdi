import { JSX as RuntimeJSX, ValdiOctaneElement, ValdiOctaneElementType } from './jsx-runtime';

// Development JSX types for tooling; execution uses the compiler writer ABI.
export namespace JSX {
  type Element = ValdiOctaneElement;
  type ElementType = ValdiOctaneElementType;
  interface IntrinsicAttributes extends RuntimeJSX.IntrinsicAttributes {}
  interface ElementChildrenAttribute extends RuntimeJSX.ElementChildrenAttribute {}
  interface IntrinsicElements extends RuntimeJSX.IntrinsicElements {}
}

export interface FragmentProps {
  readonly children?: unknown;
}

export function Fragment(props: FragmentProps): ValdiOctaneElement;

export function jsxDEV(
  type: unknown,
  props: unknown,
  key?: string | number | bigint,
  isStaticChildren?: boolean,
  source?: unknown,
  self?: unknown,
): ValdiOctaneElement;
