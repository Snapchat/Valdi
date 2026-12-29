import 'jasmine/src/jasmine';
import { bidiIsolate } from '../src/bidi';

const FSI = '\u2068';
const PDI = '\u2069';

describe('bidiIsolate', () => {
  it('wraps text in FSI/PDI', () => {
    expect(bidiIsolate('أحمد')).toBe(`${FSI}أحمد${PDI}`);
    expect(bidiIsolate('123 Main St')).toBe(`${FSI}123 Main St${PDI}`);
  });

  it('returns an empty string for empty text', () => {
    expect(bidiIsolate('')).toBe('');
  });

  it('returns an empty string for a missing value', () => {
    expect(bidiIsolate(undefined)).toBe('');
    expect(bidiIsolate(null)).toBe('');
  });
});
