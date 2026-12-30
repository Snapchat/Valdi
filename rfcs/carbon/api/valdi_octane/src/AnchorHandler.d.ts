import type { AnchorActivationHandler } from 'valdi_core/src/ValdiRuntime';
import type { ValdiChild, ValdiComponent } from './Runtime';

export interface AnchorHandlerProps {
  handler: AnchorActivationHandler;
  children: ValdiChild | (() => ValdiChild | void);
}

/** Provides link navigation for the current native Valdi context. */
export declare const AnchorHandler: ValdiComponent<AnchorHandlerProps>;
