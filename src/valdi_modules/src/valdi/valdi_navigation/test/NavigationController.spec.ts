import { Component } from 'valdi_core/src/Component';
import { INavigator, INavigatorPageVisibility, JSOnlyINavigator } from 'valdi_navigation/src/INavigator';
import { NavigationPageContext } from 'valdi_navigation/src/NavigationComponent';
import { NavigationController } from 'valdi_navigation/src/NavigationController';
import 'jasmine/src/jasmine';
import { MockNavigator } from './MockNavigator';

class TestPage extends Component {
  static componentPath = 'TestPage@valdi_navigation/test';
}

class UndecoratedPage extends Component {}

describe('NavigationController', () => {
  let mock: MockNavigator;
  let controller: NavigationController;

  beforeEach(() => {
    mock = new MockNavigator();
    controller = new NavigationController(mock);
  });

  it('throws when created without a navigator', () => {
    expect(() => new NavigationController(undefined as unknown as INavigator)).toThrowError(
      'Attempting to create a NavigationController with a missing navigator',
    );
  });

  describe('push', () => {
    it('delegates to pushComponent with the resolved page config', () => {
      controller.push(TestPage, { title: 'Hello' }, {});

      expect(mock.pushComponentCalls.length).toBe(1);
      expect(mock.pushComponentCalls[0].page.componentPath).toBe('TestPage@valdi_navigation/test');
      expect(mock.pushComponentCalls[0].animated).toBe(true);
    });

    it('passes animated option through', () => {
      controller.push(TestPage, {}, {}, { animated: false });

      expect(mock.pushComponentCalls[0].animated).toBe(false);
    });

    it('rejects a component without @NavigationPage', () => {
      expect(() => controller.push(UndecoratedPage, {}, {})).toThrowError(
        'Attempting to navigate with a Component that has not been decorated with @NavigationPage',
      );
    });
  });

  describe('present', () => {
    it('defaults wrapInPlatformNavigationController to true', () => {
      controller.present(TestPage, {}, {});

      expect(mock.presentComponentCalls.length).toBe(1);
      expect(mock.presentComponentCalls[0].page.componentPath).toBe('TestPage@valdi_navigation/test');
      expect(mock.presentComponentCalls[0].page.wrapInPlatformNavigationController).toBe(true);
    });

    it('respects wrapInPlatformNavigationController override', () => {
      controller.present(
        TestPage,
        {},
        {},
        {
          wrapInPlatformNavigationController: false,
        },
      );

      expect(mock.presentComponentCalls[0].page.wrapInPlatformNavigationController).toBe(false);
    });
  });

  describe('page config', () => {
    it('injects pageNavigationOptions into the context', () => {
      // eslint-disable-next-line @typescript-eslint/naming-convention -- matches JSOnlyINavigator.__shouldDisableMakeOpaque
      const jsNavigator = Object.assign(new MockNavigator(), { __shouldDisableMakeOpaque: true } as JSOnlyINavigator);
      const jsController = new NavigationController(jsNavigator);

      jsController.push(TestPage, {}, {}, { animated: true, pageBackgroundColor: 'red' });

      const context = jsNavigator.pushComponentCalls[0].page.componentContext as NavigationPageContext;
      expect(context.pageNavigationOptions?.pageBackgroundColor).toBe('red');
    });

    it('passes viewModel through without opaque wrapping when __shouldDisableMakeOpaque is set', () => {
      // eslint-disable-next-line @typescript-eslint/naming-convention -- matches JSOnlyINavigator.__shouldDisableMakeOpaque
      const jsNavigator = Object.assign(new MockNavigator(), { __shouldDisableMakeOpaque: true } as JSOnlyINavigator);
      const jsController = new NavigationController(jsNavigator);
      const vm = { title: 'Hello' };

      jsController.push(TestPage, vm, {});

      expect(jsNavigator.pushComponentCalls[0].page.componentViewModel).toBe(vm);
    });
  });

  describe('stack operations', () => {
    it('defaults animated to true for pop, popToSelf, and popToRoot', () => {
      controller.pop();
      controller.popToSelf();
      controller.popToRoot();

      expect(mock.pop).toHaveBeenCalledWith(true);
      expect(mock.popToSelf).toHaveBeenCalledWith(true);
      expect(mock.popToRoot).toHaveBeenCalledWith(true);
    });

    it('forwards dismiss', () => {
      controller.dismiss(false);
      expect(mock.dismiss).toHaveBeenCalledWith(false);
    });
  });

  describe('disableDismissalGesture', () => {
    it('disables and re-enables the gesture', () => {
      const reenable = controller.disableDismissalGesture();
      expect(mock.forceDisableDismissalGestureCalls).toEqual([true]);

      reenable();
      expect(mock.forceDisableDismissalGestureCalls).toEqual([true, false]);
    });

    it('keeps the gesture disabled until all callers re-enable', () => {
      const reenable1 = controller.disableDismissalGesture();
      const reenable2 = controller.disableDismissalGesture();

      reenable1();
      expect(mock.forceDisableDismissalGestureCalls).toEqual([true, true, true]);

      reenable2();
      expect(mock.forceDisableDismissalGestureCalls[3]).toBe(false);
    });
  });

  describe('registerBackButtonObserver', () => {
    it('notifies all observers on back press', () => {
      const calls: string[] = [];
      controller.registerBackButtonObserver(() => calls.push('a'));
      controller.registerBackButtonObserver(() => calls.push('b'));

      mock.backButtonObserver!();
      expect(calls).toEqual(['a', 'b']);
    });

    it('unsubscribes via the returned function', () => {
      const calls: string[] = [];
      const unsub = controller.registerBackButtonObserver(() => calls.push('a'));
      controller.registerBackButtonObserver(() => calls.push('b'));

      unsub();
      mock.backButtonObserver!();
      expect(calls).toEqual(['b']);
    });

    it('registers the native observer once and clears it after the last unsubscribe', () => {
      const unsub1 = controller.registerBackButtonObserver(() => {});
      const nativeObserver = mock.backButtonObserver;
      expect(nativeObserver).toBeTruthy();

      const unsub2 = controller.registerBackButtonObserver(() => {});
      expect(mock.backButtonObserver).toBe(nativeObserver);

      unsub1();
      expect(mock.backButtonObserver).toBe(nativeObserver);

      unsub2();
      expect(mock.backButtonObserver).toBeUndefined();
    });
  });

  describe('registerOnPausePopAfterDelay', () => {
    it('sends the delay to the navigator', () => {
      controller.registerOnPausePopAfterDelay(500);
      expect(mock.setOnPausePopAfterDelayCalls).toEqual([500]);
    });

    it('uses the most recent registration', () => {
      controller.registerOnPausePopAfterDelay(500);
      controller.registerOnPausePopAfterDelay(1000);

      expect(mock.setOnPausePopAfterDelayCalls).toEqual([500, 1000]);
    });

    it('restores the previous value after unsubscribe', () => {
      controller.registerOnPausePopAfterDelay(500);
      const unsub = controller.registerOnPausePopAfterDelay(1000);

      unsub();

      expect(mock.setOnPausePopAfterDelayCalls).toEqual([500, 1000, 500]);
    });

    it('clears the value when the last registration is removed', () => {
      const unsub = controller.registerOnPausePopAfterDelay(500);
      unsub();

      expect(mock.setOnPausePopAfterDelayCalls).toEqual([500, undefined]);
    });

    it('does not send duplicate values to native', () => {
      controller.registerOnPausePopAfterDelay(500);
      controller.registerOnPausePopAfterDelay(500);

      expect(mock.setOnPausePopAfterDelayCalls).toEqual([500]);
    });
  });

  describe('page visibility', () => {
    it('notifies observers of visibility changes', () => {
      const observed: INavigatorPageVisibility[] = [];
      controller.addPageVisibilityObserver(v => observed.push(v));

      mock.pageVisibilityObserver!(INavigatorPageVisibility.VISIBLE);
      mock.pageVisibilityObserver!(INavigatorPageVisibility.HIDDEN);

      expect(observed).toEqual([INavigatorPageVisibility.VISIBLE, INavigatorPageVisibility.HIDDEN]);
    });

    // Tracked in https://github.com/Snapchat/Valdi/issues/254
    xit('replays cached visibility to late subscribers', () => {
      controller.addPageVisibilityObserver(() => {});
      mock.pageVisibilityObserver!(INavigatorPageVisibility.VISIBLE);

      const lateObserved: INavigatorPageVisibility[] = [];
      controller.addPageVisibilityObserver(v => lateObserved.push(v));

      expect(lateObserved).toEqual([INavigatorPageVisibility.VISIBLE]);
    });

    it('stops notifying after removal', () => {
      const observed: INavigatorPageVisibility[] = [];
      const observer = (v: INavigatorPageVisibility): void => {
        observed.push(v);
      };
      controller.addPageVisibilityObserver(observer);

      mock.pageVisibilityObserver!(INavigatorPageVisibility.VISIBLE);
      controller.removePageVisibilityObserver(observer);
      mock.pageVisibilityObserver!(INavigatorPageVisibility.HIDDEN);

      expect(observed).toEqual([INavigatorPageVisibility.VISIBLE]);
    });
  });
});
