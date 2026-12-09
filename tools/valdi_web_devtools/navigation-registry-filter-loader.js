// @ts-check
/**
 * Webpack loader for the generated _navigation_registry.js. The registry lists
 * every @NavigationPage in the exported library's transitive closure. Entries
 * are lazy thunks, but webpack still bundles each target, so pages from
 * unrelated modules get compiled in. Keeps only entries for `options.modules`.
 */

/**
 * @param {string} source
 * @param {string[]} modules
 * @returns {string}
 */
function filterNavigationRegistry(source, modules) {
  const kept = new Set(modules);
  return source
    .split('\n')
    .filter(line => {
      const match = line.match(/^__r\['([^/']+)\//);
      return !match || kept.has(match[1]);
    })
    .join('\n');
}

/** @this {any} @param {string} source */
function navigationRegistryFilterLoader(source) {
  const { modules = [] } = this.getOptions ? this.getOptions() : {};
  return filterNavigationRegistry(source, modules);
}

module.exports = navigationRegistryFilterLoader;
module.exports.filterNavigationRegistry = filterNavigationRegistry;
