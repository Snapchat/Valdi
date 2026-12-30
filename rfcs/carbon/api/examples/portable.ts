// This file is type-checked, not executed. No DOM library or native host is required.
import stylex from 'stylex/src/StyleX';
import type { JSX } from 'valdi_octane/src/Intrinsics/jsx-runtime';
import type { InputElementHandle } from 'valdi_octane/src/ElementHandle';

const styles = stylex.create({
  field: { padding: 8, borderRadius: 4, color: { default: 'black', ':focus': 'blue' } },
});

const ref: { current: InputElementHandle | null } = { current: null };
const field: JSX.IntrinsicElements['input'] = {
  ...stylex.props(styles.field),
  type: 'text',
  ref,
  defaultValue: 'Carbon',
  onInput(event) {
    console.log(event.currentTarget.value);
  },
};

function observeField() {
  const element = ref.current;
  if (!element) return;

  const observer = new ResizeObserver(entries => console.log(entries[0].contentRect.width));
  observer.observe(element);
  element.focus({ preventScroll: true });
  element.setSelectionRange(0, element.value.length);
  return () => observer.disconnect();
}

const url = new URL('/data', 'https://example.org');
const controller = new AbortController();
const data = fetch(url, { signal: controller.signal }).then(response => response.text());

// @ts-expect-error A portable module cannot assume that a browser document exists.
document.querySelector('input');
// @ts-expect-error Element handles do not expose the full browser DOM.
ref.current?.parentElement;
// @ts-expect-error A control cannot be both controlled and uncontrolled.
const invalid: JSX.IntrinsicElements['input'] = { type: 'text', value: 'A', defaultValue: 'B' };
// @ts-expect-error A portable element is styled with a compiled StyleX spread.
const rawStyle: JSX.IntrinsicElements['div'] = { style: { color: 'red' } };
