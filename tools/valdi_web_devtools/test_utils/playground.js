/**
 * Serve and integration-test entry points for valdi_web_playground targets.
 * The macro generates a one-line entry that calls these with the package's
 * runfiles paths and SPA routes, so playgrounds don't carry their own copies.
 */

const path = require('path');
const { createStaticServer } = require('./static_server');

function runfilesDir() {
  const runfiles = process.env.RUNFILES_DIR || process.env.RUNFILES;
  if (!runfiles) {
    console.error('ERROR: RUNFILES_DIR not set. Run the target with `bzl run`.');
    process.exit(1);
  }
  return runfiles;
}

/**
 * @param {{ packagePath: string, routes: string[], port?: number }} config
 *   packagePath is runfiles-relative, e.g. `_main/src/valdi_web/my_playground`.
 */
function serve({ packagePath, routes, port = 3030 }) {
  const root = path.join(runfilesDir(), packagePath);
  const server = createStaticServer({
    staticDirs: [path.join(root, 'dist'), path.join(root, 'playground')],
    spaRoutes: routes,
  });
  server.listen(port, () => {
    console.log(`Valdi web playground running at http://localhost:${port}/`);
    for (const route of routes) {
      console.log(`  http://localhost:${port}${route}`);
    }
    console.log('Press Ctrl+C to stop');
  });
}

/**
 * @param {{ packagePath: string, routes: string[] }} config
 */
function test({ packagePath, routes }) {
  // Required here so `serve` doesn't need the test-only peers (jest, puppeteer).
  require('./test_runner').run({
    distPath: `${packagePath}/dist`,
    staticFilesPath: `${packagePath}/playground`,
    spaRoutes: routes,
  });
}

module.exports = { serve, test };
