const FIRST_STRONG_ISOLATE = '\u2068';
const POP_DIRECTIONAL_ISOLATE = '\u2069';

/**
 * Wraps text in Unicode first-strong isolate marks (U+2068 FSI ... U+2069 PDI).
 *
 * Use for any value interpolated into surrounding text whose direction may differ from it: a user's
 * name, an address, a username. The isolated run resolves its own direction, so an LTR value inside
 * RTL copy (or the reverse) can't reorder the words, numbers or punctuation around it.
 *
 * Empty, `null` or `undefined` text returns `''`, so callers never render `undefined`.
 *
 * @see https://www.unicode.org/reports/tr9/#Explicit_Directional_Isolates
 */
export function bidiIsolate(text: string | null | undefined): string {
  if (!text) {
    return '';
  }
  return `${FIRST_STRONG_ISOLATE}${text}${POP_DIRECTIONAL_ISOLATE}`;
}
