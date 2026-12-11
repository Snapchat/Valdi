import { startPlayground } from 'valdi-web-devtools';
import './setup';
import * as helloPage from './pages/hello';

startPlayground({
  title: 'Valdi Hello (Experimental)',
  routes: { '/': { name: 'Hello', render: container => helloPage.render(container as HTMLElement) } },
});
