import 'jasmine/src/jasmine';
import { FocusManager } from '../src/App';
import { parseInput } from '../src/keys';

describe('FocusManager', () => {
  function makeManager(): FocusManager {
    const manager = new FocusManager();
    manager.register({ id: 'a' });
    manager.register({ id: 'b' });
    manager.register({ id: 'c' });
    return manager;
  }

  it('moves focus forward with tab', () => {
    const manager = makeManager();
    manager.handleKey(parseInput('\t')[0]);
    expect(manager.activeId).toBe('a');
    manager.handleKey(parseInput('\t')[0]);
    expect(manager.activeId).toBe('b');
  });

  it('moves focus to the previous element with shift+tab', () => {
    const manager = makeManager();
    manager.focus('b');
    expect(manager.handleKey(parseInput('\x1b[Z')[0])).toBe(true);
    expect(manager.activeId).toBe('a');
    manager.handleKey(parseInput('\x1b[Z')[0]);
    expect(manager.activeId).toBe('c');
  });

  it('notifies the newly focused element when the previous one unregisters in its callback', () => {
    const manager = new FocusManager();
    const a = manager.register({ id: 'a' });
    const b = manager.register({ id: 'b' });
    manager.focus('a');
    const focusedChanges: boolean[] = [];
    a.onChange(isFocused => {
      if (!isFocused) {
        a.dispose();
      }
    });
    b.onChange(isFocused => focusedChanges.push(isFocused));

    manager.focus('b');

    expect(focusedChanges).toEqual([true]);
  });
});
