import type { JSXElementConstructor } from 'octane';
import type { SignalHandle } from 'octane/signals';
import type { StyleXElementStyle } from 'stylex/src/StyleXElementStyle';
import { ElementIntrinsicElements } from '../ElementTemplateElements';

// Type-only TSRX facade shared by portable DOM and native element compilation.

declare const VALDI_OCTANE_ELEMENT: unique symbol;

export interface ValdiOctaneElement {
  readonly [VALDI_OCTANE_ELEMENT]: true;
}

export type ValdiOctaneElementType = keyof ElementIntrinsicElements | JSXElementConstructor<never>;

type SignalBinding<Value> = [NonNullable<Value>] extends [never] ? Value : Value | SignalHandle<Value>;

type SignalElementAttributes<Attributes> = {
  [Attribute in keyof Attributes]: Attribute extends
    | 'key'
    | 'ref'
    | 'type'
    | 'viewFactory'
    | 'defaultValue'
    | 'defaultChecked'
    | `on${string}`
    | `valdi-on${string}`
    ? Attributes[Attribute]
    : Attribute extends 'style'
      ? SignalBinding<StyleXElementStyle | undefined>
      : Attribute extends 'children'
        ?
            | Attributes[Attribute]
            | SignalBinding<Extract<Attributes[Attribute], string | number | boolean | null | undefined>>
        : SignalBinding<Attributes[Attribute]>;
};

type SignalIntrinsicElements = {
  [Tag in keyof ElementIntrinsicElements]: SignalElementAttributes<ElementIntrinsicElements[Tag]>;
};

export namespace JSX {
  type Element = ValdiOctaneElement;
  type ElementType = ValdiOctaneElementType;

  interface IntrinsicAttributes {
    key?: unknown;
  }

  interface ElementChildrenAttribute {
    children: unknown;
  }

  interface IntrinsicElements extends SignalIntrinsicElements {}
}

export function jsx(type: ValdiOctaneElementType, props: unknown, key?: string | number | bigint): ValdiOctaneElement;
export const jsxs: typeof jsx;
export function Fragment(props: { children?: unknown }): ValdiOctaneElement;
