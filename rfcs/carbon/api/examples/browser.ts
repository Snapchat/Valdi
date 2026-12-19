// This file uses the browser's ambient declarations, not Portable.d.ts.
export function readFields() {
  return Array.from(document.querySelectorAll('input'), input => ({
    name: input.name,
    value: input.value,
    parent: input.parentElement,
  }));
}
