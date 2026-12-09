// @ts-check
/**
 * Webpack loader for compiled Valdi JS. Rewrites top-level
 * `const x_1 = require("...")` so each import goes through lazy-require.js.
 * Bare `require(...)` statements (side-effect imports) and requires inside
 * functions are left alone, matching what the native module loader defers.
 */
const LAZY_REQUIRE_PATH = require.resolve('./lazy-require');
const TOP_LEVEL_REQUIRE = /^(const|var|let) ([A-Za-z_$][\w$]*) = require\(("[^"]+"|'[^']+')\);$/gm;

/**
 * @param {string} source
 * @returns {string}
 */
function rewriteLazyRequires(source) {
  let rewrote = false;
  const output = source.replace(TOP_LEVEL_REQUIRE, (_match, kind, name, request) => {
    rewrote = true;
    return `${kind} ${name} = __valdiLazyRequire(() => require(${request}));`;
  });
  if (!rewrote) return source;
  return `var __valdiLazyRequire = require(${JSON.stringify(LAZY_REQUIRE_PATH)});\n${output}`;
}

/** @this {any} @param {string} source */
function lazyRequireLoader(source) {
  return rewriteLazyRequires(source);
}

module.exports = lazyRequireLoader;
module.exports.rewriteLazyRequires = rewriteLazyRequires;
