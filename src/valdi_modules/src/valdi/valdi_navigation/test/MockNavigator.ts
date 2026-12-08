import { INavigator, INavigatorPageConfig, INavigatorPageVisibility } from 'valdi_navigation/src/INavigator';

export class MockNavigator implements INavigator {
  pushComponentCalls: { page: INavigatorPageConfig; animated: boolean }[] = [];
  presentComponentCalls: { page: INavigatorPageConfig; animated: boolean }[] = [];
  forceDisableDismissalGestureCalls: boolean[] = [];
  setOnPausePopAfterDelayCalls: (number | undefined)[] = [];

  backButtonObserver: (() => void) | undefined;
  pageVisibilityObserver: ((visibility: INavigatorPageVisibility) => void) | undefined;

  pop = jasmine.createSpy('pop');
  popToRoot = jasmine.createSpy('popToRoot');
  popToSelf = jasmine.createSpy('popToSelf');
  dismiss = jasmine.createSpy('dismiss');

  pushComponent(page: INavigatorPageConfig, animated: boolean): void {
    this.pushComponentCalls.push({ page, animated });
  }

  presentComponent(page: INavigatorPageConfig, animated: boolean): void {
    this.presentComponentCalls.push({ page, animated });
  }

  forceDisableDismissalGesture(forceDisable: boolean): void {
    this.forceDisableDismissalGestureCalls.push(forceDisable);
  }

  setBackButtonObserver(observer: (() => void) | undefined): void {
    this.backButtonObserver = observer;
  }

  setOnPausePopAfterDelay(delayMs: number | undefined): void {
    this.setOnPausePopAfterDelayCalls.push(delayMs);
  }

  setPageVisibilityObserver(observer: ((visibility: INavigatorPageVisibility) => void) | undefined): void {
    this.pageVisibilityObserver = observer;
  }
}
