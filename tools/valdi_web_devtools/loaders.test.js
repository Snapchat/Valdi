'use strict';

const test = require('node:test');
const assert = require('node:assert');
const { rewriteLazyRequires } = require('./lazy-require-loader');
const { filterNavigationRegistry } = require('./navigation-registry-filter-loader');
const lazyRequire = require('./lazy-require');

test('rewrites top-level requires and leaves side-effect requires alone', () => {
  const source = [
    'const a_1 = require("../a.js");',
    "var b = require('b/src/b');",
    "require('./side-effect');",
    'function f() { const c = require("c"); }',
  ].join('\n');
  const output = rewriteLazyRequires(source);
  assert.match(output, /^var __valdiLazyRequire = require\(/);
  assert.match(output, /const a_1 = __valdiLazyRequire\(\(\) => require\("\.\.\/a\.js"\)\);/);
  assert.match(output, /var b = __valdiLazyRequire\(\(\) => require\('b\/src\/b'\)\);/);
  assert.match(output, /^require\('\.\/side-effect'\);$/m);
  assert.match(output, /const c = require\("c"\);/);
});

test('leaves files without top-level requires untouched', () => {
  const source = 'exports.x = 1;';
  assert.strictEqual(rewriteLazyRequires(source), source);
});

test('lazy proxy defers evaluation until first access', () => {
  let loads = 0;
  const mod = lazyRequire(() => {
    loads++;
    return { value: 42, fn: () => 'called' };
  });
  assert.strictEqual(loads, 0);
  assert.strictEqual(mod.value, 42);
  assert.strictEqual(mod.fn(), 'called');
  assert.deepStrictEqual(Object.keys(mod), ['value', 'fn']);
  assert.strictEqual(loads, 1);
});

test('lazy proxy stays callable for function exports', () => {
  const fn = lazyRequire(() => (x) => x * 2);
  assert.strictEqual(fn(21), 42);
});

test('filters navigation registry entries to the kept modules', () => {
  const source = [
    'var __r = (globalThis.__valdiNavigationPages = globalThis.__valdiNavigationPages || {});',
    "__r['keep/src/Page'] = function() { return require('./keep/src/Page'); };",
    "__r['drop/src/Page'] = function() { return require('./drop/src/Page'); };",
  ].join('\n');
  const output = filterNavigationRegistry(source, ['keep']);
  assert.match(output, /keep\/src\/Page/);
  assert.doesNotMatch(output, /drop\/src\/Page/);
  assert.match(output, /^var __r/);
});
