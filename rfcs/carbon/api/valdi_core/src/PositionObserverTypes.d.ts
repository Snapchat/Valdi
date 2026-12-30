/** A snapshot of an Element's bounds in viewport (web) or Valdi root (native) coordinates. */
export interface PositionObserverEntry {
  readonly target: Element;
  readonly boundingClientRect: DOMRectReadOnly;
}

export interface PositionObserver {
  observe(target: Element): void;
  unobserve(target: Element): void;
  disconnect(): void;
}

export type PositionObserverCallback = (entries: PositionObserverEntry[], observer: PositionObserver) => void;

export interface PositionObserverConstructor {
  readonly prototype: PositionObserver;
  new (callback: PositionObserverCallback): PositionObserver;
}
