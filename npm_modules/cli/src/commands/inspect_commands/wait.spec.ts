import 'jasmine';
import type { RemoteContext } from '../../utils/daemonClient';
import { findMatch, findNode, nodeMatches, validateWaitArguments, waitFor } from './wait';
import type { Probe, WaitMatch } from './wait';

const tree = {
  tag: 'App',
  key: '__component4',
  children: [
    {
      tag: 'view',
      key: 'row',
      element: { id: 1, attributes: { accessibilityId: 'gear', onTap: '<function />' } },
      children: [{ tag: 'label', key: 'title', element: { id: 2, attributes: { value: 'Settings' } } }],
    },
    { tag: 'label', key: 'other', element: { id: 3, attributes: { value: 'Rasterize' } } },
  ],
};

const contexts: RemoteContext[] = [
  { id: '1', rootComponentName: 'Home' },
  { id: '2', rootComponentName: 'Settings' },
] as RemoteContext[];

function makeProbe(trees: Record<string, unknown>, available: RemoteContext[] = contexts): Probe {
  return {
    listContexts: () => Promise.resolve(available),
    getTree: id => Promise.resolve(trees[id]),
  };
}

function fakeClock() {
  let time = 0;
  return {
    now: () => time,
    sleep: (ms: number) => {
      time += ms;
      return Promise.resolve();
    },
  };
}

describe('inspect wait', () => {
  describe('matching', () => {
    it('requires every given criterion to match the same node', () => {
      const row = findNode(tree, { key: 'row' });
      if (!row) throw new Error('fixture is missing the row node');
      expect(nodeMatches(row, { tag: 'view', accessibilityId: 'gear' })).toBe(true);
      expect(nodeMatches(row, { tag: 'view', accessibilityId: 'other' })).toBe(false);
      expect(nodeMatches(row, { tag: 'label', accessibilityId: 'gear' })).toBe(false);
    });

    it('matches text as a substring of the value attribute', () => {
      expect(findNode(tree, { text: 'Sett' })?.key).toBe('title');
      expect(findNode(tree, { text: 'missing' })).toBeUndefined();
    });

    it('finds nodes by key and by tag, depth first in document order', () => {
      expect(findNode(tree, { key: 'other' })?.element?.id).toBe(3);
      expect(findNode(tree, { tag: 'label' })?.key).toBe('title');
    });

    it('accepts a tree returned as an array', () => {
      expect(findNode([tree], { accessibilityId: 'gear' })?.element?.id).toBe(1);
    });
  });

  describe('findMatch', () => {
    it('skips a context that unmounted between listing and reading its tree', async () => {
      const probe: Probe = {
        listContexts: () => Promise.resolve(contexts),
        getTree: id => (id === '1' ? Promise.reject(new Error('No context with id 1')) : Promise.resolve(tree)),
      };
      const match = await findMatch(probe, { accessibilityId: 'gear' });
      expect(match?.contextId).toBe('2');
    });

    it('treats a context with no root node yet as not matching', async () => {
      const probe: Probe = {
        listContexts: () => Promise.resolve(contexts),
        getTree: () => Promise.reject(new Error('No root node')),
      };
      expect(await findMatch(probe, { accessibilityId: 'gear' })).toBeUndefined();
    });

    it('still reports other tree errors', async () => {
      const probe: Probe = {
        listContexts: () => Promise.resolve(contexts),
        getTree: () => Promise.reject(new Error('Connection closed unexpectedly')),
      };
      await expectAsync(findMatch(probe, { accessibilityId: 'gear' })).toBeRejectedWithError(
        'Connection closed unexpectedly',
      );
    });

    it('matches a context by root component without fetching trees', async () => {
      const probe = makeProbe({});
      probe.getTree = () => Promise.reject(new Error('should not fetch'));
      const match = await findMatch(probe, { rootComponent: 'Settings' });
      expect(match).toEqual({ contextId: '2', rootComponentName: 'Settings' });
    });

    it('searches every context unless one is given', async () => {
      const probe = makeProbe({ '1': { tag: 'App' }, '2': tree });
      const anywhere = await findMatch(probe, { accessibilityId: 'gear' });
      expect(anywhere?.contextId).toBe('2');
      expect(await findMatch(probe, { accessibilityId: 'gear' }, '1')).toBeUndefined();
    });

    it('limits node criteria to contexts with the given root component', async () => {
      const probe = makeProbe({ '1': tree, '2': { tag: 'App' } });
      expect(await findMatch(probe, { rootComponent: 'Settings', accessibilityId: 'gear' })).toBeUndefined();
    });

    it('reports the element id, tag and key of the matched node', async () => {
      const probe = makeProbe({ '2': tree });
      expect(await findMatch(probe, { text: 'Rasterize' }, '2')).toEqual({
        contextId: '2',
        rootComponentName: 'Settings',
        elementId: 3,
        tag: 'label',
        key: 'other',
      });
    });
  });

  describe('waitFor', () => {
    const found: WaitMatch = { contextId: '2', rootComponentName: 'Settings' };

    it('returns as soon as the match appears and counts the polls', async () => {
      const clock = fakeClock();
      let calls = 0;
      const result = await waitFor(
        () => Promise.resolve(++calls === 3 ? found : undefined),
        {},
        {
          gone: false,
          timeoutMs: 5000,
          intervalMs: 250,
          ...clock,
        },
      );
      expect(result.matched).toBe(true);
      expect(result.polls).toBe(3);
      expect(result.elapsedMs).toBe(500);
      expect(result.match).toEqual(found);
    });

    it('gives up before the timeout and reports the last poll', async () => {
      const clock = fakeClock();
      const result = await waitFor(
        () => Promise.resolve(),
        {},
        {
          gone: false,
          timeoutMs: 1000,
          intervalMs: 300,
          ...clock,
        },
      );
      expect(result.matched).toBe(false);
      expect(result.elapsedMs).toBeLessThanOrEqual(1000);
      expect(result.polls).toBe(4);
    });

    it('waits for the match to disappear with gone', async () => {
      const clock = fakeClock();
      let calls = 0;
      const result = await waitFor(
        () => Promise.resolve(++calls < 3 ? found : undefined),
        {},
        {
          gone: true,
          timeoutMs: 5000,
          intervalMs: 100,
          ...clock,
        },
      );
      expect(result.matched).toBe(true);
      expect(result.gone).toBe(true);
      expect(result.polls).toBe(3);
      expect(result.match).toBeUndefined();
    });

    it('times out when a gone match never disappears', async () => {
      const clock = fakeClock();
      const result = await waitFor(
        () => Promise.resolve(found),
        {},
        {
          gone: true,
          timeoutMs: 500,
          intervalMs: 250,
          ...clock,
        },
      );
      expect(result.matched).toBe(false);
      expect(result.match).toEqual(found);
    });
  });

  describe('validateWaitArguments', () => {
    it('requires at least one criterion', () => {
      expect(() => validateWaitArguments({}, 1000, 100)).toThrowError(/at least one/);
    });

    it('rejects a non-positive timeout or interval', () => {
      expect(() => validateWaitArguments({ key: 'a' }, 0, 100)).toThrowError(/--timeout-ms/);
      expect(() => validateWaitArguments({ key: 'a' }, 1000, -1)).toThrowError(/--interval-ms/);
      expect(() => validateWaitArguments({ key: 'a' }, Number.NaN, 100)).toThrowError(/--timeout-ms/);
    });

    it('accepts a single criterion', () => {
      expect(() => validateWaitArguments({ rootComponent: 'Home' }, 1000, 100)).not.toThrow();
    });
  });
});
