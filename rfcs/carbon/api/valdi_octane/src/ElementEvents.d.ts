import type { TouchEventState } from 'valdi_tsx/src/GestureEvents';
import type {
  ButtonElementHandle,
  ElementIdentity,
  FocusableElementHandle,
  FormElementHandle,
  InputElementHandle,
  PopoverElementHandle,
} from './ElementHandle';

/** Native callbacks have a logical handle; web callbacks use the DOM element and browser events where possible. */
export interface ElementEvent<Handle> {
  /** Valid during synchronous dispatch. Capture the handle or values before awaiting. */
  readonly currentTarget: Handle;
}

export interface ElementAnimationEvent<Handle> extends ElementEvent<Handle> {
  readonly animationName: string;
}

export interface ElementTransitionEvent<Handle> extends ElementEvent<Handle> {
  readonly propertyName: string;
}

export interface ElementToggleEvent<Handle> extends ElementEvent<Handle> {
  readonly oldState: 'open' | 'closed';
  readonly newState: 'open' | 'closed';
  readonly source: PopoverElementHandle | null;
  readonly cancelable: boolean;
  readonly defaultPrevented: boolean;
  preventDefault(): void;
}

/** Submission is application-owned; the portable form never navigates or sends a request. */
export interface ElementSubmitEvent extends ElementEvent<FormElementHandle> {
  readonly submitter: ButtonElementHandle | null;
}

export interface ElementTimedEvent<Handle> extends ElementEvent<Handle> {
  /** Monotonic milliseconds from the event context's time origin. */
  readonly timeStamp: number;
}

/** Coordinates are logical pixels relative to the native root, or CSS pixels relative to the browser viewport on web. */
export interface ElementClickEvent<Handle> extends ElementTimedEvent<Handle> {
  /** Non-pointer activation reports zero for both coordinates. */
  readonly clientX: number;
  readonly clientY: number;
}

export enum ElementPointerType {
  Unknown = '',
  Mouse = 'mouse',
  Pen = 'pen',
  Touch = 'touch',
}

export enum ElementWheelDeltaMode {
  Pixel = 0,
  Line = 1,
  Page = 2,
}

/** Pointer boundary/movement notification. Native hosts currently observe mouse and pen input. */
export interface ElementPointerEvent<Handle> extends ElementClickEvent<Handle> {
  readonly pointerType: ElementPointerType;
}

/** Observes input without cancelling scrolling. Positive deltas mean right/down. */
export interface ElementWheelEvent<Handle> extends ElementClickEvent<Handle> {
  readonly deltaX: number;
  readonly deltaY: number;
  readonly deltaZ: number;
  readonly deltaMode: ElementWheelDeltaMode;
  readonly altKey: boolean;
  readonly ctrlKey: boolean;
  readonly metaKey: boolean;
  readonly shiftKey: boolean;
}

export interface ElementLongPressEvent<Handle> extends ElementClickEvent<Handle> {
  /** Ended includes interruption; it does not imply successful completion. */
  readonly state: TouchEventState;
}

export interface ElementPanEvent<Handle> extends ElementLongPressEvent<Handle> {
  /** Cumulative displacement from the gesture start, in logical units. */
  readonly deltaX: number;
  readonly deltaY: number;
  /** Logical units per second. */
  readonly velocityX: number;
  readonly velocityY: number;
}

export interface ElementPinchEvent<Handle> extends ElementLongPressEvent<Handle> {
  /** Cumulative scale relative to the gesture start; 1 is unchanged. */
  readonly scale: number;
}

export interface ElementRotationEvent<Handle> extends ElementLongPressEvent<Handle> {
  /** Cumulative radians from the gesture start. */
  readonly rotation: number;
}

export interface ElementBubblingEvent<Handle> extends ElementEvent<Handle> {
  /** The original element, even when an ancestor is handling the event. */
  readonly target: ElementIdentity;
  stopPropagation(): void;
}

export interface ElementKeyboardEvent<Handle> extends ElementBubblingEvent<Handle> {
  readonly key: string;
  readonly repeat: boolean;
  readonly altKey: boolean;
  readonly ctrlKey: boolean;
  readonly metaKey: boolean;
  readonly shiftKey: boolean;
  readonly isComposing: boolean;
  readonly cancelable: boolean;
  readonly defaultPrevented: boolean;
  preventDefault(): void;
}

export interface ElementInputEvent<Handle extends InputElementHandle> extends ElementEvent<Handle> {
  readonly inputType: string;
  /** The edit's inserted data, not the complete control value. */
  readonly data: string | null;
  readonly isComposing: boolean;
}

/** Synchronous cancellation of an edit before it is applied. */
export interface ElementBeforeInputEvent<Handle extends InputElementHandle> extends ElementInputEvent<Handle> {
  readonly cancelable: boolean;
  readonly defaultPrevented: boolean;
  preventDefault(): void;
}

export interface TextSelectionMenuAction {
  readonly id: string;
  readonly title: string;
}

export interface TextSelectionMenuActionEvent {
  readonly id: string;
  readonly selectedText: string;
}

/** Observational callbacks; no propagation or cancellation methods are provided. */
export interface ElementInteractionAttributes<Handle> {
  'valdi-onPointerEnter'?: (event: ElementPointerEvent<Handle>) => void;
  'valdi-onPointerMove'?: (event: ElementPointerEvent<Handle>) => void;
  'valdi-onPointerLeave'?: (event: ElementPointerEvent<Handle>) => void;
  'valdi-onWheel'?: (event: ElementWheelEvent<Handle>) => void;
  /** Non-bubbling entry into the element's subtree, including native mouse and pen hover. */
  onMouseEnter?: (event: ElementEvent<Handle>) => void;
  /** Non-bubbling exit from the element's subtree, including native mouse and pen hover. */
  onMouseLeave?: (event: ElementEvent<Handle>) => void;
  'valdi-onClick'?: (event: ElementClickEvent<Handle>) => void;
  'valdi-onDoubleClick'?: (event: ElementClickEvent<Handle>) => void;
  'valdi-onLongPress'?: (event: ElementLongPressEvent<Handle>) => void;
  'valdi-onPan'?: (event: ElementPanEvent<Handle>) => void;
  'valdi-onPinch'?: (event: ElementPinchEvent<Handle>) => void;
  'valdi-onRotate'?: (event: ElementRotationEvent<Handle>) => void;
  /** Hold duration in seconds. */
  'valdi-longPressDuration'?: number;
}

export interface ElementFocusAttributes<Handle extends FocusableElementHandle> {
  onFocus?: (event: ElementEvent<Handle>) => void;
  onBlur?: (event: ElementEvent<Handle>) => void;
  /** Bubbles from the focused element unless a handler stops propagation. */
  'valdi-onKeyDown'?: (event: ElementKeyboardEvent<Handle>) => void;
  'valdi-onKeyUp'?: (event: ElementKeyboardEvent<Handle>) => void;
}
