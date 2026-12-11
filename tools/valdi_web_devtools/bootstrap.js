// @ts-check
/**
 * Browser bootstrap shared by valdi_web playgrounds. Must run before any
 * compiled Valdi module evaluates, so call it from the top of the playground's
 * setup file.
 *
 * Bare `_navigation_registry` / `web_renderer/...` requests resolve through the
 * `resolve.modules` entry createWebpackConfig adds for the exported library's
 * src/, and `valdi-native/...` through its alias for native/, so nothing here
 * depends on the package name.
 */
require('./setup');

/**
 * Installs `globalThis.require` for module paths the web runtime can't find in
 * its generated registries. ValdiWebRuntime falls back to a host require for
 * these (Vite hosts expose their whole graph this way); a webpack bundle can
 * only serve paths it saw statically, so callers list them.
 *
 * @param {Record<string, () => unknown>} modules
 */
function installHostRequire(modules) {
  /** @type {any} */ (globalThis).require = (/** @type {string} */ id) => {
    const load = modules[id];
    if (!load) {
      throw new Error(`valdi-web-devtools: no host module registered for ${id}`);
    }
    return load();
  };
}


/**
 * @typedef {Object} BootstrapOptions
 * @property {boolean} [displayFromWindow] - report the window as the display.
 *   The web DeviceBridge reports the physical screen; a playground rendering into
 *   a phone-sized frame wants the frame's size instead.
 * @property {Record<string, unknown>} [deviceBridge] - extra DeviceBridge overrides.
 * @property {Record<string, unknown>} [moduleOverrides] - more `__valdiModuleOverrides`
 *   entries, keyed by native module id.
 * @property {Record<string, () => unknown>} [hostModules] - see installHostRequire.
 */

/**
 * Loads the generated registries, installs module overrides, then boots the
 * web runtime.
 *
 * @param {BootstrapOptions} [options]
 * @returns {{ ValdiWebRenderer: any, moduleLoader: any }}
 */
function bootstrapValdiWeb(options = {}) {
  require('_navigation_registry');
  require('_worker_registry');
  require('_image_registry');

  const overrides = { ...(/** @type {any} */ (globalThis).__valdiModuleOverrides || {}), ...options.moduleOverrides };
  /** @type {any} */
  let deviceBridge;
  if (options.displayFromWindow || options.deviceBridge) {
    const defaults = require('valdi-native/valdi_core/web/DeviceBridge');
    const display = options.displayFromWindow
      ? { getDisplayWidth: () => window.innerWidth, getDisplayHeight: () => window.innerHeight }
      : {};
    deviceBridge = { ...defaults, ...display, ...options.deviceBridge };
    overrides['valdi_core/DeviceBridge'] = deviceBridge;
  }
  /** @type {any} */ (globalThis).__valdiModuleOverrides = overrides;

  if (options.hostModules) {
    installHostRequire(options.hostModules);
  }

  // The webpack bundle never reads __valdiModuleOverrides (only the Vite runtime does),
  // so register the overrides on the module loader directly. Must happen before
  // ValdiWebRenderer loads, since Device caches DeviceBridge on first import.
  // The runtime creates globalThis.moduleLoader, so load it first.
  require('web_renderer/src/ValdiWebRuntime');
  const { getModuleLoader } = require('valdi_core/src/ModuleLoaderGlobal');
  const moduleLoader = getModuleLoader();
  if (deviceBridge) {
    moduleLoader.registerModule('valdi_core/src/DeviceBridge', () => deviceBridge);
  }
  for (const [id, value] of Object.entries(options.moduleOverrides || {})) {
    moduleLoader.registerModule(id, () => value);
  }

  const { ValdiWebRenderer } = require('web_renderer/src/ValdiWebRenderer');
  return { ValdiWebRenderer, moduleLoader };
}

module.exports = { bootstrapValdiWeb, installHostRequire };
