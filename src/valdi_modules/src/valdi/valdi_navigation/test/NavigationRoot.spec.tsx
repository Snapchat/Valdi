import { $slot } from 'valdi_core/src/CompilerIntrinsics';
import { NavigationPageContext } from 'valdi_navigation/src/NavigationComponent';
import { NavigationController } from 'valdi_navigation/src/NavigationController';
import { NavigationRoot } from 'valdi_navigation/src/NavigationRoot';
import 'jasmine/src/jasmine';
import { valdiIt } from 'valdi_test/test/JSXTestUtils';
import { MockNavigator } from './MockNavigator';

// Tests cover path 1 only (navigator already in context). Path 2
// (no context, creates NavigationView) requires the module loader,
// Device API, and animation system.

describe('NavigationRoot', () => {
  valdiIt('provides a NavigationController and renders children', async driver => {
    let receivedController: NavigationController | undefined;
    const context: NavigationPageContext = { navigator: new MockNavigator() };

    const nodes = driver.render(() => {
      <NavigationRoot context={context}>
        {$slot((controller: NavigationController) => {
          receivedController = controller;
          <label value="Home" />;
        })}
      </NavigationRoot>;
    });

    expect(receivedController).toBeInstanceOf(NavigationController);
    expect(nodes.length).toBe(1);
  });
});
