// Type-only excerpts from Octane 0.36.0 for reviewing this snapshot without browser globals.
interface NativeReadSubscription {
    (): void;
    observation?: {
        setObserved(observed: boolean): void;
    };
}
export declare const SIGNAL_HANDLE: unique symbol;
export declare const SIGNAL_BINDING_READ: unique symbol;
export declare const SIGNAL_BINDING_SUBSCRIBE: unique symbol;
export declare const SIGNAL_BINDING_IDENTITY: unique symbol;
declare const SIGNAL_BINDING_RETIRED: unique symbol;
export type ConnectionState = 'none' | 'connecting' | 'open' | 'closed';
interface SnapshotActivity {
    readonly refreshing: boolean;
    readonly connection: ConnectionState;
    readonly complete: boolean;
    readonly requestKey?: string;
}
export type SignalSnapshot<T> = SnapshotActivity & ({
    readonly status: 'ready';
    readonly value: T;
} | {
    readonly status: 'idle';
} | {
    readonly status: 'pending';
} | {
    readonly status: 'error';
    readonly error: unknown;
});
export interface SignalHandle<T> {
    readonly [SIGNAL_HANDLE]: true;
    readonly [SIGNAL_BINDING_READ]: () => T;
    /** @internal Observe invalidation; optional teardown replaces the owning scope's final invalidation. */
    readonly [SIGNAL_BINDING_SUBSCRIBE]: (notify: () => void, onRetire?: () => void, speculative?: boolean) => NativeReadSubscription;
    /** @internal Whether the handle's own owner retired, as `onRetire` would report. Failure paths only. */
    readonly [SIGNAL_BINDING_RETIRED]?: () => boolean;
    readonly [SIGNAL_BINDING_IDENTITY]: () => SignalBindingIdentity;
    readonly key: string;
    readonly kind: 'signal' | 'derived' | 'async';
    get(): T;
    latest(): T | undefined;
    latest<F>(fallback: F): T | F;
    snapshot(): SignalSnapshot<T>;
    /** Subscriptions do not deliver an initial notification. */
    subscribe(notify: () => void): () => void;
}
export interface SignalBindingIdentity {
    readonly scope: 'document' | 'instance';
    readonly nodeKey: string;
}
