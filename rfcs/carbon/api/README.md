# Carbon API snapshot

This directory lets you review the proposed types without installing a renderer,
changing a Valdi application, or loading the DOM into a portable module. These
are **declarations only**. They do not add Carbon support to the compiler or
install any global values.

## Try the two environments

With TypeScript 5.3.3, run these commands from this directory:

```sh
tsc -p tsconfig.json
tsc -p tsconfig.browser.json
```

- [Portable example](examples/portable.ts): style a text input, listen for
  edits, observe its size and fetch data. The four `@ts-expect-error` lines are
  checks: compilation must fail there if the intended restrictions hold.
- [Browser example](examples/browser.ts): use `document` and navigate the DOM.
  This project uses the standard DOM libraries; it does not load the portable
  declarations. It illustrates ambient types, not Octane's full DOM template API.

To experiment, edit the examples in a copy of this directory. The two
configurations select different libraries, not different runtime targets.
They check ordinary TypeScript, not the TSRX parser or renderer.

## Read the proposal

- [Portable globals](Portable.d.ts) supplement ECMAScript **instead of**
  `lib.dom`. A type such as `Document` does not imply a `document` value.
- [Element tags and attributes](valdi_octane/src/ElementTemplateElements.d.ts)
  are indexed by `ElementIntrinsicElements`. Start there for individual tags,
  including the [SVG subset](valdi_octane/src/SVGTemplateElements.d.ts).
- [TSRX intrinsic types](valdi_octane/src/Intrinsics/jsx-runtime.d.ts) map
  these declarations to the authoring surface, including signal bindings and
  the opaque result of [StyleX](stylex/src/StyleX.d.ts). For template props,
  inspect `JSX.IntrinsicElements['input']`, not just the underlying element.
- [Events](valdi_octane/src/ElementEvents.d.ts) and
  [handles](valdi_octane/src/ElementHandle.d.ts) define what a callback or
  ref can access. A portable handle is not the entire DOM node.
- [PositionObserver](valdi_core/src/PositionObserver.d.ts) is also available
  through a module import. [AnchorHandler](valdi_octane/src/AnchorHandler.d.ts)
  describes native link handling. Capability checks are declarations, not a
  guarantee that a particular host implements a feature.

## Scope and attribution

The supporting Valdi modules contain only the declarations needed for this
proposal. They are not replacements for the full modules. To keep this snapshot
self-contained, the portable project maps two Octane imports to
[type excerpts from Octane 0.36.0](support/octane/) rather than loading its
browser declarations. Those excerpts are for review only; applications should
use the actual Octane package.

The portable library contains declarations selected from TypeScript 5.3.3
and the TypeScript DOM library ([@types/web 0.0.357](https://www.npmjs.com/package/@types/web/v/0.0.357)),
under the [Apache 2.0 license](LICENSE-Apache-2.0.txt). The
[StyleX types](stylex/LICENSE) and [Octane excerpts](support/octane/LICENSE)
retain their respective MIT notices.
