// @ts-check
/**
 * Mirrors valdi_core's ModuleLoader: require() hands back a proxy and the module
 * evaluates on first property access. Valdi code relies on this to break import
 * cycles, which webpack's eager CommonJS otherwise turns into undefined exports.
 * The proxy target is an arrow function so modules exporting a function stay callable.
 *
 * @param {() => any} load
 * @returns {any}
 */
module.exports = function lazyRequire(load) {
  let loaded = false;
  let exportsObj;
  const resolve = () => {
    if (!loaded) {
      exportsObj = load();
      loaded = true;
    }
    return exportsObj;
  };
  return new Proxy(() => {}, {
    get: (_target, key) => resolve()[key],
    set: (_target, key, value) => {
      resolve()[key] = value;
      return true;
    },
    has: (_target, key) => key in resolve(),
    ownKeys: () => Reflect.ownKeys(resolve()),
    getOwnPropertyDescriptor: (_target, key) => {
      const descriptor = Reflect.getOwnPropertyDescriptor(resolve(), key);
      if (descriptor) descriptor.configurable = true;
      return descriptor;
    },
    apply: (_target, thisArg, args) => Reflect.apply(resolve(), thisArg, args),
  });
};
