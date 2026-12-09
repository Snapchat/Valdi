// @ts-check
/**
 * Page shell for valdi_web playgrounds: landing page, route dispatch, optional
 * phone frame, and the `valdiTestStatus` globals the puppeteer test runner polls.
 */

/**
 * @typedef {Object} PlaygroundRoute
 * @property {string} name - label on the landing page.
 * @property {(target: HTMLElement | ShadowRoot) => void} render
 */

/**
 * @typedef {Object} ToolbarButton
 * @property {string} label
 * @property {(frameWindow: any) => void} onClick - receives the embedded page's window.
 */

/**
 * @typedef {Object} PlaygroundOptions
 * @property {string} title - landing page heading.
 * @property {Record<string, PlaygroundRoute>} routes - keyed by path. A path also
 *   matches its sub-paths (`/demo/x` renders `/demo`).
 * @property {{ href: string, label: string }[]} [links] - landing page links;
 *   defaults to one per route.
 * @property {boolean} [shadowRoot] - render into an open shadow root on #app.
 * @property {{ width: number, height: number, toolbar?: ToolbarButton[] }} [phoneFrame] -
 *   outside `?embedded=true`, show the route in an iframe of this size instead.
 */

function setStatus(/** @type {'success' | 'error'} */ status, /** @type {string | null} */ error = null) {
  const w = /** @type {any} */ (window);
  w.valdiTestStatus = status;
  w.__valdiTestBootstrapStatus = { loaded: status === 'success', error };
}

function showLandingPage(container, title, links) {
  container.innerHTML = '';
  const wrapper = document.createElement('div');
  wrapper.style.cssText = 'padding: 40px; font-family: -apple-system, BlinkMacSystemFont, sans-serif;';
  const heading = document.createElement('h1');
  heading.textContent = title;
  const list = document.createElement('ul');
  list.style.cssText = 'list-style: none; padding: 0;';
  for (const link of links) {
    const item = document.createElement('li');
    item.style.cssText = 'margin: 10px 0;';
    const anchor = document.createElement('a');
    anchor.href = link.href;
    anchor.textContent = link.label;
    anchor.style.cssText = 'font-size: 18px;';
    item.appendChild(anchor);
    list.appendChild(item);
  }
  wrapper.append(heading, list);
  container.appendChild(wrapper);
  setStatus('success');
}

function createButton(label, onClick) {
  const el = document.createElement('button');
  el.textContent = label;
  el.style.cssText =
    'padding: 6px 14px; border: 1px solid #ccc; border-radius: 4px; background: #f5f5f5; cursor: pointer; font-family: inherit; font-size: 13px;';
  el.addEventListener('click', onClick);
  return el;
}

function showPhoneFrame(container, frame) {
  container.innerHTML = '';
  container.style.cssText = 'display: flex; flex-direction: column; align-items: center; padding: 20px;';

  const border = document.createElement('div');
  border.style.cssText = `border: 1px solid #ccc; border-radius: 8px; overflow: hidden; width: ${frame.width}px; height: ${frame.height}px;`;

  // Forward the outer query string so params that pick a fixture or sample survive.
  const params = new URLSearchParams(window.location.search);
  params.set('embedded', 'true');
  const iframe = document.createElement('iframe');
  iframe.src = window.location.pathname + '?' + params.toString();
  iframe.style.cssText = `width: ${frame.width}px; height: ${frame.height}px; border: none;`;
  iframe.setAttribute('frameborder', '0');
  iframe.addEventListener('load', () => {
    try {
      const inner = /** @type {any} */ (iframe.contentWindow);
      const w = /** @type {any} */ (window);
      if (!inner.__valdiTestBootstrapStatus) {
        throw new Error('embedded playground did not report bootstrap status');
      }
      w.valdiTestStatus = inner.valdiTestStatus;
      w.__valdiTestBootstrapStatus = inner.__valdiTestBootstrapStatus;
    } catch (e) {
      console.warn('Could not read iframe status:', e);
      setStatus('error', e && e.message ? e.message : String(e));
    }
  });
  border.appendChild(iframe);
  container.appendChild(border);

  if (frame.toolbar && frame.toolbar.length) {
    const bar = document.createElement('div');
    bar.style.cssText = 'display: flex; gap: 8px; margin-top: 12px;';
    for (const button of frame.toolbar) {
      bar.appendChild(createButton(button.label, () => button.onClick(iframe.contentWindow)));
    }
    container.appendChild(bar);
  }
}

function findRoute(routes, path) {
  for (const [prefix, route] of Object.entries(routes)) {
    if (path === prefix || path.startsWith(prefix + '/')) return route;
  }
  return undefined;
}

/**
 * @param {PlaygroundOptions} options
 */
function startPlayground(options) {
  const init = () => {
    const container = document.getElementById('app');
    if (!container) {
      setStatus('error', 'Missing #app container');
      console.error('Missing #app container');
      return;
    }

    const path = window.location.pathname;
    const route = findRoute(options.routes, path);
    const isEmbedded = new URLSearchParams(window.location.search).get('embedded') === 'true';

    try {
      if (!route) {
        const links =
          options.links || Object.entries(options.routes).map(([href, r]) => ({ href, label: r.name }));
        showLandingPage(container, options.title, links);
      } else if (options.phoneFrame && !isEmbedded) {
        showPhoneFrame(container, options.phoneFrame);
      } else {
        container.innerHTML = '';
        route.render(options.shadowRoot ? container.attachShadow({ mode: 'open' }) : container);
        setStatus('success');
      }
    } catch (error) {
      const message = error && error.message ? error.message : String(error);
      console.error('✗ Error initializing playground:', error);
      setStatus('error', message);
      const box = document.createElement('div');
      box.style.cssText = 'padding: 20px; color: #721c24; background: #f8d7da;';
      // Messages can echo query params, so never parse them as HTML.
      box.textContent = '✗ Error: ' + message;
      (container.shadowRoot || container).replaceChildren(box);
    }
  };

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', init);
  } else {
    init();
  }
}

module.exports = { startPlayground };
