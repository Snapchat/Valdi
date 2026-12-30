declare global {
  // Keep browser DOM refs compatible with the portable element identity.
  interface Element {
    readonly __valdiElementBrand: never;
  }
}

/**
 * Stable logical identity shared by rendered elements, events, and observers.
 */
export interface ElementIdentity {
  /** Type-only identity; this property does not exist at runtime. */
  readonly __valdiElementBrand: never;
}

export interface RenderedElementHandle extends ElementIdentity {
  animate(keyframes: Keyframe[], options?: number | KeyframeAnimationOptions): Animation;
  /** Reveal this element in its scrollable ancestors without moving focus. */
  scrollIntoView(options?: boolean | ElementScrollIntoViewOptions): void;
}

export interface ElementFocusOptions {
  /** Focus without revealing the control in ancestor scroll containers. */
  preventScroll?: boolean;
}

export interface ElementScrollIntoViewOptions {
  behavior?: ElementScrollBehavior;
  block?: ElementScrollLogicalPosition;
  inline?: ElementScrollLogicalPosition;
}

export type ElementScrollLogicalPosition = 'start' | 'center' | 'end' | 'nearest';

export interface ElementShowPopoverOptions {
  source?: PopoverElementHandle;
}

export interface ElementTogglePopoverOptions extends ElementShowPopoverOptions {
  force?: boolean;
}

export interface PopoverElementHandle extends RenderedElementHandle {
  showPopover(options?: ElementShowPopoverOptions): void;
  hidePopover(): void;
  togglePopover(options?: boolean | ElementTogglePopoverOptions): boolean;
}

export interface FocusableElementHandle extends PopoverElementHandle {
  focus(options?: ElementFocusOptions): void;
  blur(): void;
}

export type ElementSelectionMode = 'select' | 'start' | 'end' | 'preserve';
/** Browser-compatible values describing the active end of a text selection. */
export type ElementSelectionDirection = 'forward' | 'backward' | 'none';

export interface ValueElementHandle extends FocusableElementHandle {
  readonly value: string;
}

export interface HiddenInputElementHandle extends PopoverElementHandle {
  readonly value: string;
}

export interface NumberInputElementHandle extends ValueElementHandle {}
export interface DateInputElementHandle extends ValueElementHandle {}
export interface ButtonElementHandle extends FocusableElementHandle {}

/** Text and selection offsets refer to the current logical value, in UTF-16 units. */
export interface InputElementHandle extends ValueElementHandle {
  /** Null for input type=email, whose partial-selection methods are unsupported. */
  readonly selectionStart: number | null;
  readonly selectionEnd: number | null;
  readonly selectionDirection: ElementSelectionDirection | null;
  select(): void;
  setSelectionRange(start: number, end: number, direction?: ElementSelectionDirection): void;
  setRangeText(replacement: string): void;
  setRangeText(replacement: string, start: number, end: number, selectionMode?: ElementSelectionMode): void;
}

export interface TextAreaElementHandle extends InputElementHandle {
  readonly selectionStart: number;
  readonly selectionEnd: number;
  readonly selectionDirection: ElementSelectionDirection;
}

export interface CheckboxElementHandle extends FocusableElementHandle {
  readonly checked: boolean;
  readonly value: string;
}

export interface RadioElementHandle extends CheckboxElementHandle {}

export interface SelectElementHandle extends FocusableElementHandle {
  readonly value: string;
}

export type ElementScrollBehavior = 'auto' | 'instant' | 'smooth';

export interface ElementScrollOptions {
  left?: number;
  top?: number;
  behavior?: ElementScrollBehavior;
}

/** Native getters read the latest delivered layout snapshot; observe content resizing before adjusting scroll. */
export interface ScrollableElementHandle extends FocusableElementHandle {
  readonly scrollLeft: number;
  readonly scrollTop: number;
  /** Full scrolling-area dimensions, in integer logical pixels (CSS pixels on web). */
  readonly scrollWidth: number;
  readonly scrollHeight: number;
  /** Inner viewport dimensions including padding, excluding borders and scrollbar space. */
  readonly clientWidth: number;
  readonly clientHeight: number;
  /** Observe onScrollEnd to learn when scrolling has settled. */
  scrollTo(options?: ElementScrollOptions): void;
  scrollTo(x: number, y: number): void;
  scrollBy(options?: ElementScrollOptions): void;
  scrollBy(x: number, y: number): void;
}

export interface FormElementHandle extends ScrollableElementHandle {}

export interface ImageElementHandle extends FocusableElementHandle {
  readonly complete: boolean;
  readonly currentSrc: string;
  readonly naturalWidth: number;
  readonly naturalHeight: number;
}

export interface MediaError {
  /** Aborted, network, decode, or unsupported source, respectively. */
  readonly code: MediaErrorCode;
  readonly message: string;
}

export interface ElementHandleRef<Handle> {
  current: Handle | null;
}

export type MediaErrorCode = 1 | 2 | 3 | 4;

/** Playback subset implemented by the native video adapter. */
export interface VideoPlaybackHandle {
  /** Playback position and duration are in seconds. */
  currentTime: number;
  readonly duration: number;
  readonly error: MediaError | null;
  playbackRate: number;
  volume: number;
  play(): Promise<void>;
  pause(): void;
}

/** Playback controls and common focus commands for a rendered video. */
export interface VideoElementHandle extends VideoPlaybackHandle, FocusableElementHandle {}
