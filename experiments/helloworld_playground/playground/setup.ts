/**
 * Minimal setup. Runtime stubs + HMR attach.
 */

const { bootstrapValdiWeb } = require('valdi-web-devtools/bootstrap');

const { ValdiWebRenderer } = bootstrapValdiWeb();
const { ComponentPrototype } = require('hello_experiment_npm/src/valdi_core/src/ComponentPrototype');

declare const module: { hot?: unknown };
if (module.hot) {
  const { attachHmr } = require('valdi-web-devtools');
  attachHmr(ValdiWebRenderer, {
    newPrototype: () => ComponentPrototype.instanceWithNewId(),
  });
}

export { ValdiWebRenderer };
