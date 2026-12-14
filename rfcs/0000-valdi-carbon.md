# RFC: Valdi Carbon

- Status: Draft
- Author(s): @scorsin-oai
- Discussion: [#258](https://github.com/Snapchat/Valdi/discussions/258)
- Implementation: No implementation pull requests yet.

## Summary

**Valdi Carbon** proposes taking a subset of the Web’s UI APIs as the
starting point for native UI in Valdi. Authors write Octane function
components in `.tsrx`. On mobile, Valdi implements the supported elements,
styles and interactions natively, without a WebView. On web, Octane renders
directly to the DOM and the browser applies the CSS. Existing Valdi class
components keep their TSX semantics.

This RFC proposes the [API declarations](carbon/api/) and behavior for review,
not a switch to a new renderer.

**[Download the interactive showcase and API reference](https://github.com/Snapchat/Valdi/raw/85ad50c0bb18068d13b21a0545fdf70022a56c58/valdi-carbon.zip)**
(9.7 MB ZIP). Unzip it and open `valdi-carbon.html` in a browser. The seven
demos, source examples, mobile recordings and searchable API reference work
offline. The download is a review aid, not part of the proposed SDK.

## Motivation

Valdi already lets us share UI across platforms. Why choose Web APIs as the
common vocabulary?

**AI models know the Web.** In the showcase’s first demo, the mountain
behind the lens blurs while the label stays sharp. Ask a model to build
that effect and it already knows the difference between `filter` and
`backdrop-filter`. If Valdi accepts the same property with the same meaning,
the model can use what it knows without first learning a Valdi-specific
way to describe the effect.

**The Web is expressive.** CSS and SVG let authors describe sophisticated
effects declaratively. In the demos, an SVG mask cuts a window into the
night sky, a 3D transform tilts a stack of concert passes, and staggered
keyframes open an aperture one blade at a time. We want that expressive
range in native UI, with the renderer running the animation instead of
application JavaScript updating each blade on every frame.

**Less JavaScript to ship.** Starting with a mobile-specific API often
means shipping JavaScript to translate it into something the browser
already understands. Carbon reverses that direction. For example, StyleX
can emit `backdrop-filter` as CSS on web and Valdi can implement the effect
on mobile. The goal is zero extra JavaScript for that translation. The
application and Octane still ship, and Valdi-specific interactions can
still require adapters.

## Detailed design

### A module chooses types; a target chooses how to render

Add `type_environment` to `valdi_module`. The choice is local to that module,
not inherited from its dependencies. It selects the host declarations for
`.ts`, `.tsx` and `.tsrx` files while retaining the project's ECMAScript
libraries. Only TSRX also changes its intrinsic element types with this setting.

| Environment | Ambient APIs | TSRX elements and refs |
| --- | --- | --- |
| `"portable"` (proposed default) | A reviewed subset of Web APIs, including URL, Fetch, abort signals, streams, encoding, timers, messaging and observers. No ambient `window` or `document`. | Carbon Element declarations on **both** web and native. |
| `"browser"` | TypeScript's DOM and DOM iterable libraries. | Octane's DOM types, including browser-specific events, attributes and refs. |

For example, this is valid in either environment:

```ts
export function searchTerm(href: string) {
  return new URL(href).searchParams.get('q') ?? '';
}
```

A browser module can call `searchTerm(document.location.href)`. A portable
module cannot refer to `document`, even when compiling for web. A native host
can supply the URL as a string instead. Keep a browser-specific implementation
behind a portable interface so its consumers need no DOM declarations.
Selecting Browser does **not** install a DOM on a device or select a renderer.
This is a type-checking boundary, not a runtime sandbox.

Generate the Portable declarations from a pinned TypeScript version and a
reviewed list of globals and members. Referring to a type does not imply its
constructor exists: an observer can accept an `Element` identity without
exposing `new Element()` or a mutable DOM tree. Some names have narrower
signatures than their browser counterparts. For example, portable
`structuredClone(value)` does not accept a transfer list. Check the same
declarations in the compiler and in the editor after `valdi projectsync`.

### Octane components and TSRX templates

Octane supplies the function-component model, hooks and compiler. TSRX is
the TypeScript template syntax. An `@{` body combines ordinary TypeScript with
elements and control flow; it does not return a JSX object. For example:

```tsrx
import { useState } from 'octane';

export function Counter() @{
  const [count, setCount] = useState(0);
  <div>
    <button type="button" valdi-onClick={() => setCount(count + 1)}>
      Increment
    </button>
    <p>Count: {count}</p>
    @if (count > 0) {
      <button type="button" valdi-onClick={() => setCount(0)}>Reset</button>
    }
  </div>
}
```

The compiler checks the authored template, including event payloads and
children, and maps diagnostics back to that file. Octane's Strong mode checks
render purity and immutable snapshots, infers effect dependencies and
memoizes computations. An explicitly keyed loop such as
`@for (const item of items; key item.id) { … }` preserves a row's state when it
moves. Removing the row releases its effects and refs. Hooks are an Octane
facility, not a new API on Valdi's `Component` class.

Include `.tsrx` sources and the `valdi_octane` dependency in the portable
module. The same named export (for example, `Counter@counter/src/Counter`)
can be an application root on both targets:

- **Web:** `valdi_web_application(renderer = "octane", …)` mounts the compiled
  component in the DOM. The existing `"valdi"` bootstrap stays the default.
  A web application can also host a Carbon subtree in `WebOctaneBridge`.
- **Native:** the compiler emits calls to Valdi's Octane adapter. Valdi owns
  reconciliation, component lifetime and event delivery. A standalone native
  Element document starts with a `div`. Its layout uses Taffy; the surrounding
  class-based TSX tree, if any, keeps Yoga. The native adapter implements the
  supported hook lifecycle on Valdi's scheduler.

### Browser-compatible elements, not a browser emulator

The [declarations](carbon/api/) specify tag-specific attributes, allowed
children, style values, event payloads and handle methods. They cover semantic
text and containers, controls, lists, tables, media and a subset of SVG.
Use StyleX to define and compose styles; the compiler lowers supported rules to
native properties on device and emits browser styles for web. Native flex and
grid layout, inline text and the table subset do not implement every CSS
formatting rule. For example, an ordinary block `div` inside a native text
flow is invalid.

These examples describe **Portable** templates. On web, the Valdi compiler
binds their gestures and form events before Octane emits DOM code. Browser
templates use Octane's DOM event types and bypass that adaptation.

| Operation | Web | Native Element tree |
| --- | --- | --- |
| Read a ref or an event's `currentTarget` | The actual DOM element. | The same stable logical handle for that element, even if its backing view is recycled. A text input exposes methods such as `focus()` and `setSelectionRange()`. |
| Observe size changes | Pass the DOM element to `ResizeObserver`. | Observe the handle directly. Dimensions reflect the latest delivered layout; reading them does not synchronously lay out the UI. |
| Activate a button | The web compiler binds `valdi-onClick` to browser activation. | A typed click event reports the handle and root-relative coordinates. Valdi-specific gesture attributes use the `valdi-` prefix. |
| Show a popover | Browser popover behavior. | The owning Element root presents it above its content. An embedded root cannot present outside its bounds. |
| Submit a form | Carbon’s web adapter suppresses browser navigation and delivers the submit event. | Validate and notify the application; no implicit HTTP request or navigation. |

Type acceptance alone is not a promise of identical behavior. For example,
`img.decoding` is a browser hint, and `embed-view` needs a native view factory.
The reference must distinguish declarations, supported behavior and
host-specific limitations. Standard browser APIs should retain the browser's
implementation on web. A native capability must be available on the host
before a component relies on it.

The initial target is iOS and Android native views, the web DOM and supported
SnapDrawing behavior on macOS. SnapDrawing can draw a tree without supplying
every platform control or media loader. Linux remains a development and test
host; this proposal makes no new Linux shipping commitment. Server rendering,
hydration and a general-purpose DOM on native are out of scope.

### Adoption and delivery

Keep a boundary between the two native element vocabularies. Mount a TSRX
component in a TSX layout with `adaptOctaneComponent`, or register a TSX class
for use in TSRX with `adaptValdiComponent`. Each side measures its own subtree;
inherited Element styles and keyed moves do not cross the boundary. The
adapters are not a way to mix arbitrary primitives in a single document.

Review the type environment and declarations first. Follow with independently
testable changes for the compiler and editor, web mounting, native Element
services and controls, and the adapters. Each implementation PR should link
back here and identify the subset it enables. Use the native API version
check (`supportsElementAPI()`) to choose an existing TSX fallback on older
hosts. Significant changes to shared runtime paths also require the
[usual runtime tweaks](../CONTRIBUTING.md#safe-changes), defaulting to the old
behavior, including on failures. A version check is not a rollback switch.

## Automated test strategy

These are acceptance criteria for the implementation PRs, not claims about
what the declarations alone can run. Extend the following CI jobs:

| Suite | Cases that must fail on a regression |
| --- | --- |
| Compiler Swift Unit Tests on macOS and companion tests on Linux | Compile matched Portable and Browser fixtures for TS, TSX and TSRX. Reject `document`, a transfer list and invalid handle methods in Portable; accept the DOM cases in Browser. Include a mixed dependency graph, source ranges, editor configuration and a type-library regeneration diff. |
| Valdi CI: API Surface Check and smoke tests | Diff the reviewed API against generated declarations. Build a conventional TSX app and a Carbon app from a clean checkout. Verify that the default web entry point and existing TSX output do not change. |
| Valdi CI: valdi_web Integration Test | In a browser, mount the counter, increment and reset it, reorder keyed rows, focus an input and observe a resize. Verify DOM identity and cleanup after unmount. Run the same portable fixture through the web bridge. |
| Valdi CI: macOS C++ & Platform Tests and Snapshot Tests | Exercise native handle identity through culling, TSX adapter measurement, old-host fallback, layout invalidation and accessibility. Compare logical output and per-renderer images for flex, grid, wrapping, RTL, SVG and popovers. Use per-platform baselines for font and control differences. |
| Android Instrumentation Tests and iOS platform tests | Drive real controls: type, edit a selection, activate, scroll, dismiss a popover and restore focus. Check event order and handle identity. Run Espresso and Objective-C integration coverage on import where it is not public. |
| Valdi ASan and TSan Integration Tests | Destroy the owning context during pending observer delivery, effect cleanup and view recycling. Fail on a callback into a disposed context, leaked subscriptions, a race or invalid memory access. |

Run native fixtures with the supported JS engines and with shared runtime
tweaks both off and on. Test unsupported host versions separately from
disabled tweaks. For screen readers, automate the projected accessibility
tree and manually verify spoken order and focus recovery with VoiceOver and
TalkBack; a tree assertion cannot establish what the user actually hears.

## Compatibility

This PR only adds a proposal and reviewable type definitions, outside the
active TypeScript configuration. It does not install globals, add runtime
dependencies or change existing builds.

The proposed Portable default **can break type checking** for modules that
currently receive `lib.dom` from their base configuration. Before changing
that default, compile existing modules in both environments, identify accidental
DOM usage, and mark genuine browser implementations explicitly. A module that
must run on device should isolate or replace DOM calls, not simply opt into
Browser to silence an error. Follow [Valdi's compatibility and deprecation
policy](../VERSIONING.md) for any breaking default change. Existing class
components do not need to migrate to TSRX.

## Alternatives considered

- **Expose all DOM types everywhere.** Convenient for browser libraries, but
  `document.querySelector()` passes checking in native code with no document.
- **Build separate TSX and DOM components.** This preserves today's model but
  duplicates templates and interaction logic even when their behavior agrees.
- **Render HTML in a WebView on device.** More browser coverage, but a second
  UI runtime owns layout, input and accessibility instead of Valdi.

## Drawbacks and risks

The compiler gains Octane, TSRX and parser dependencies, and native builds
gain a second layout engine. Measure build time, release binary size, startup,
memory and frame cost for both an unchanged TSX app and an app using Carbon.
Maintaining two hook implementations and a subset of evolving Web APIs risks
subtle differences in timing, focus and identity. Shared behavioral fixtures
and explicit support notes are as important as matching names.

## Unresolved questions

- Should existing modules retain their current type environment until a major
  release, with Portable initially enabled only by explicit selection or for
  newly generated modules?
- Which elements and Web API families must have full native coverage before
  the first supported release, and which should remain experimental?
- Which differences in timing, rendering and accessibility warrant a platform
  restriction in the type system rather than a documented behavior difference?
