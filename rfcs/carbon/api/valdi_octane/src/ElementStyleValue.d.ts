/** Expression results are validated by the native binding for the consuming property. */
export type ElementStyleExpression = `var(${string})` | `env(${string})` | `calc(${string})`;

export type ElementStyleValue<T> = T | ElementStyleExpression | ElementConditionalValue<T>;

type SelectorAtom =
  | ':empty'
  | ':only-child'
  | ':first-child'
  | ':last-child'
  | `${':nth-child' | ':nth-last-child'}(${string})`
  | ':hover'
  | ':active'
  | ':enabled'
  | ':disabled'
  | ':focus'
  | ':focus-visible'
  | ':focus-within'
  | ':popover-open'
  | `:dir(${'ltr' | 'rtl'})`;

type CSSWhitespace = ' ' | '\t' | '\n' | '\r' | '\f';
type SelectorListName = ':is' | ':not';
type SelectorTerm =
  | SelectorAtom
  | `${SelectorListName}(${SelectorAtom | `${SelectorListName}(${string})`}${'' | `:${string}` | `,${string}` | `${CSSWhitespace}${string}`})`
  | `${SelectorListName}(${CSSWhitespace}${string})`;

/** Defaults are considered first; other matching branches retain declaration order. */
export type ElementConditionalValue<T> = {
  readonly [state in SelectorTerm | `${SelectorTerm}:${string}`]?: ElementStyleValue<T>;
} & {
  readonly default?: ElementStyleValue<T>;
  readonly [query: `@media ${string}` | `@container ${string}` | `@supports ${string}` | `@supports(${string}`]:
    | ElementStyleValue<T>
    | undefined;
};
