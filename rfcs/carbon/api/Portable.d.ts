/*! *****************************************************************************
Copyright (c) Microsoft Corporation. All rights reserved.
Licensed under the Apache License, Version 2.0 (the "License"); you may not use
this file except in compliance with the License. You may obtain a copy of the
License at http://www.apache.org/licenses/LICENSE-2.0

THIS CODE IS PROVIDED ON AN *AS IS* BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY
KIND, EITHER EXPRESS OR IMPLIED, INCLUDING WITHOUT LIMITATION ANY IMPLIED
WARRANTIES OR CONDITIONS OF TITLE, FITNESS FOR A PARTICULAR PURPOSE,
MERCHANTABLITY OR NON-INFRINGEMENT.

See the Apache Version 2.0 License for specific language governing permissions
and limitations under the License.
***************************************************************************** */

// Portable API proposal. Generated declaration snapshot; load instead of lib.dom.
// Supported Valdi web APIs, extracted from TypeScript 5.3.3 (Apache-2.0).
// Selected newer declarations use the compiler's pinned @typescript/lib-dom package (Apache-2.0).
// Add this library alongside the configured ECMAScript libs, never alongside lib.dom.

interface MediaQueryList extends EventTarget {
  readonly matches: boolean;
  readonly media: string;
  onchange: ((this: MediaQueryList, ev: MediaQueryListEvent) => any) | null;
  addListener(callback: ((this: MediaQueryList, ev: MediaQueryListEvent) => any) | null): void;
  removeListener(callback: ((this: MediaQueryList, ev: MediaQueryListEvent) => any) | null): void;
  addEventListener<K extends keyof MediaQueryListEventMap>(
    type: K,
    listener: (this: MediaQueryList, ev: MediaQueryListEventMap[K]) => any,
    options?: boolean | AddEventListenerOptions,
  ): void;
  addEventListener(
    type: string,
    listener: EventListenerOrEventListenerObject,
    options?: boolean | AddEventListenerOptions,
  ): void;
  removeEventListener<K extends keyof MediaQueryListEventMap>(
    type: K,
    listener: (this: MediaQueryList, ev: MediaQueryListEventMap[K]) => any,
    options?: boolean | EventListenerOptions,
  ): void;
  removeEventListener(
    type: string,
    listener: EventListenerOrEventListenerObject,
    options?: boolean | EventListenerOptions,
  ): void;
}

interface EventTarget {
  addEventListener(
    type: string,
    callback: EventListenerOrEventListenerObject | null,
    options?: AddEventListenerOptions | boolean,
  ): void;
  dispatchEvent(event: Event): boolean;
  removeEventListener(
    type: string,
    callback: EventListenerOrEventListenerObject | null,
    options?: EventListenerOptions | boolean,
  ): void;
}

type EventListenerOrEventListenerObject = EventListener | EventListenerObject;

interface EventListener {
  (evt: Event): void;
}

interface Event {
  readonly bubbles: boolean;
  readonly cancelable: boolean;
  readonly composed: boolean;
  readonly isTrusted: boolean;
  readonly timeStamp: DOMHighResTimeStamp;
  readonly target: EventTarget | null;
  readonly currentTarget: EventTarget | null;
  readonly eventPhase: number;
  readonly defaultPrevented: boolean;
  cancelBubble: boolean;
  returnValue: boolean;
  readonly type: string;
  preventDefault(): void;
  stopPropagation(): void;
  stopImmediatePropagation(): void;
  composedPath(): EventTarget[];
}

type DOMHighResTimeStamp = number;

interface EventListenerObject {
  handleEvent(object: Event): void;
}

interface AddEventListenerOptions extends EventListenerOptions {
  once?: boolean;
  passive?: boolean;
  signal?: AbortSignal;
}

interface EventListenerOptions {
  capture?: boolean;
}

interface AbortSignal extends EventTarget {
  readonly aborted: boolean;
  onabort: ((this: AbortSignal, ev: Event) => any) | null;
  readonly reason: any;
  throwIfAborted(): void;
  addEventListener<K extends keyof AbortSignalEventMap>(
    type: K,
    listener: (this: AbortSignal, ev: AbortSignalEventMap[K]) => any,
    options?: boolean | AddEventListenerOptions,
  ): void;
  addEventListener(
    type: string,
    listener: EventListenerOrEventListenerObject,
    options?: boolean | AddEventListenerOptions,
  ): void;
  removeEventListener<K extends keyof AbortSignalEventMap>(
    type: K,
    listener: (this: AbortSignal, ev: AbortSignalEventMap[K]) => any,
    options?: boolean | EventListenerOptions,
  ): void;
  removeEventListener(
    type: string,
    listener: EventListenerOrEventListenerObject,
    options?: boolean | EventListenerOptions,
  ): void;
}

interface AbortSignalEventMap {
  abort: Event;
}

interface MediaQueryListEvent extends Event {
  readonly matches: boolean;
  readonly media: string;
}

interface MediaQueryListEventMap {
  change: MediaQueryListEvent;
}

interface URL {
  hash: string;
  host: string;
  hostname: string;
  href: string;
  toString(): string;
  readonly origin: string;
  password: string;
  pathname: string;
  port: string;
  protocol: string;
  search: string;
  readonly searchParams: URLSearchParams;
  username: string;
  toJSON(): string;
}

interface URLSearchParams {
  readonly size: number;
  append(name: string, value: string): void;
  delete(name: string, value?: string): void;
  get(name: string): string | null;
  getAll(name: string): string[];
  has(name: string, value?: string): boolean;
  set(name: string, value: string): void;
  sort(): void;
  toString(): string;
  forEach(callbackfn: (value: string, key: string, parent: URLSearchParams) => void, thisArg?: any): void;
  [Symbol.iterator](): IterableIterator<[string, string]>;
  entries(): IterableIterator<[string, string]>;
  keys(): IterableIterator<string>;
  values(): IterableIterator<string>;
}

interface Headers {
  append(name: string, value: string): void;
  delete(name: string): void;
  get(name: string): string | null;
  getSetCookie(): string[];
  has(name: string): boolean;
  set(name: string, value: string): void;
  forEach(callbackfn: (value: string, key: string, parent: Headers) => void, thisArg?: any): void;
  [Symbol.iterator](): IterableIterator<[string, string]>;
  entries(): IterableIterator<[string, string]>;
  keys(): IterableIterator<string>;
  values(): IterableIterator<string>;
}

interface Request extends Body {
  readonly cache: RequestCache;
  readonly credentials: RequestCredentials;
  readonly destination: RequestDestination;
  readonly headers: Headers;
  readonly integrity: string;
  readonly keepalive: boolean;
  readonly method: string;
  readonly mode: RequestMode;
  readonly redirect: RequestRedirect;
  readonly referrer: string;
  readonly referrerPolicy: ReferrerPolicy;
  readonly signal: AbortSignal;
  readonly url: string;
  clone(): Request;
}

interface Body {
  readonly body: ReadableStream<Uint8Array> | null;
  readonly bodyUsed: boolean;
  arrayBuffer(): Promise<ArrayBuffer>;
  blob(): Promise<Blob>;
  formData(): Promise<FormData>;
  json(): Promise<any>;
  text(): Promise<string>;
}

interface ReadableStream<R = any> {
  readonly locked: boolean;
  cancel(reason?: any): Promise<void>;
  getReader(options: { mode: 'byob' }): ReadableStreamBYOBReader;
  getReader(): ReadableStreamDefaultReader<R>;
  getReader(options?: ReadableStreamGetReaderOptions): ReadableStreamReader<R>;
  pipeThrough<T>(transform: ReadableWritablePair<T, R>, options?: StreamPipeOptions): ReadableStream<T>;
  pipeTo(destination: WritableStream<R>, options?: StreamPipeOptions): Promise<void>;
  tee(): [ReadableStream<R>, ReadableStream<R>];
}

interface ReadableStreamBYOBReader extends ReadableStreamGenericReader {
  read<T extends ArrayBufferView>(view: T): Promise<ReadableStreamReadResult<T>>;
  releaseLock(): void;
}

interface ReadableStreamGenericReader {
  readonly closed: Promise<undefined>;
  cancel(reason?: any): Promise<void>;
}

type ReadableStreamReadResult<T> = ReadableStreamReadValueResult<T> | ReadableStreamReadDoneResult<T>;

interface ReadableStreamReadValueResult<T> {
  done: false;
  value: T;
}

interface ReadableStreamReadDoneResult<T> {
  done: true;
  value?: T;
}

interface ReadableStreamDefaultReader<R = any> extends ReadableStreamGenericReader {
  read(): Promise<ReadableStreamReadResult<R>>;
  releaseLock(): void;
}

interface ReadableStreamGetReaderOptions {
  mode?: ReadableStreamReaderMode;
}

type ReadableStreamReaderMode = 'byob';

type ReadableStreamReader<T> = ReadableStreamDefaultReader<T> | ReadableStreamBYOBReader;

interface ReadableWritablePair<R = any, W = any> {
  readable: ReadableStream<R>;
  writable: WritableStream<W>;
}

interface WritableStream<W = any> {
  readonly locked: boolean;
  abort(reason?: any): Promise<void>;
  close(): Promise<void>;
  getWriter(): WritableStreamDefaultWriter<W>;
}

interface WritableStreamDefaultWriter<W = any> {
  readonly closed: Promise<undefined>;
  readonly desiredSize: number | null;
  readonly ready: Promise<undefined>;
  abort(reason?: any): Promise<void>;
  close(): Promise<void>;
  releaseLock(): void;
  write(chunk?: W): Promise<void>;
}

interface StreamPipeOptions {
  preventAbort?: boolean;
  preventCancel?: boolean;
  preventClose?: boolean;
  signal?: AbortSignal;
}

interface Blob {
  readonly size: number;
  readonly type: string;
  arrayBuffer(): Promise<ArrayBuffer>;
  slice(start?: number, end?: number, contentType?: string): Blob;
  stream(): ReadableStream<Uint8Array>;
  text(): Promise<string>;
}

interface FormData {
  append(name: string, value: string | Blob): void;
  append(name: string, value: string): void;
  append(name: string, blobValue: Blob, filename?: string): void;
  delete(name: string): void;
  get(name: string): FormDataEntryValue | null;
  getAll(name: string): FormDataEntryValue[];
  has(name: string): boolean;
  set(name: string, value: string | Blob): void;
  set(name: string, value: string): void;
  set(name: string, blobValue: Blob, filename?: string): void;
  forEach(callbackfn: (value: FormDataEntryValue, key: string, parent: FormData) => void, thisArg?: any): void;
  [Symbol.iterator](): IterableIterator<[string, FormDataEntryValue]>;
  entries(): IterableIterator<[string, FormDataEntryValue]>;
  keys(): IterableIterator<string>;
  values(): IterableIterator<FormDataEntryValue>;
}

type FormDataEntryValue = File | string;

interface File extends Blob {
  readonly lastModified: number;
  readonly name: string;
}

type RequestCache = 'default' | 'force-cache' | 'no-cache' | 'no-store' | 'only-if-cached' | 'reload';

type RequestCredentials = 'include' | 'omit' | 'same-origin';

type RequestDestination =
  | ''
  | 'audio'
  | 'audioworklet'
  | 'document'
  | 'embed'
  | 'font'
  | 'frame'
  | 'iframe'
  | 'image'
  | 'manifest'
  | 'object'
  | 'paintworklet'
  | 'report'
  | 'script'
  | 'sharedworker'
  | 'style'
  | 'track'
  | 'video'
  | 'worker'
  | 'xslt';

type RequestMode = 'cors' | 'navigate' | 'no-cors' | 'same-origin';

type RequestRedirect = 'error' | 'follow' | 'manual';

type ReferrerPolicy =
  | ''
  | 'no-referrer'
  | 'no-referrer-when-downgrade'
  | 'origin'
  | 'origin-when-cross-origin'
  | 'same-origin'
  | 'strict-origin'
  | 'strict-origin-when-cross-origin'
  | 'unsafe-url';

interface Response extends Body {
  readonly headers: Headers;
  readonly ok: boolean;
  readonly redirected: boolean;
  readonly status: number;
  readonly statusText: string;
  readonly type: ResponseType;
  readonly url: string;
  clone(): Response;
}

type ResponseType = 'basic' | 'cors' | 'default' | 'error' | 'opaque' | 'opaqueredirect';

interface ReadableByteStreamController {
  readonly byobRequest: ReadableStreamBYOBRequest | null;
  readonly desiredSize: number | null;
  close(): void;
  enqueue(chunk: ArrayBufferView): void;
  error(e?: any): void;
}

interface ReadableStreamBYOBRequest {
  readonly view: ArrayBufferView | null;
  respond(bytesWritten: number): void;
  respondWithNewView(view: ArrayBufferView): void;
}

interface ReadableStreamDefaultController<R = any> {
  readonly desiredSize: number | null;
  close(): void;
  enqueue(chunk?: R): void;
  error(e?: any): void;
}

interface WritableStreamDefaultController {
  readonly signal: AbortSignal;
  error(e?: any): void;
}

interface TransformStream<I = any, O = any> {
  readonly readable: ReadableStream<O>;
  readonly writable: WritableStream<I>;
}

interface TransformStreamDefaultController<O = any> {
  readonly desiredSize: number | null;
  enqueue(chunk?: O): void;
  error(reason?: any): void;
  terminate(): void;
}

interface ByteLengthQueuingStrategy extends QueuingStrategy<ArrayBufferView> {
  readonly highWaterMark: number;
  readonly size: QueuingStrategySize<ArrayBufferView>;
}

interface QueuingStrategy<T = any> {
  highWaterMark?: number;
  size?: QueuingStrategySize<T>;
}

interface QueuingStrategySize<T = any> {
  (chunk: T): number;
}

interface CountQueuingStrategy extends QueuingStrategy {
  readonly highWaterMark: number;
  readonly size: QueuingStrategySize;
}

interface TextEncoder extends TextEncoderCommon {
  encode(input?: string): Uint8Array;
  encodeInto(source: string, destination: Uint8Array): TextEncoderEncodeIntoResult;
}

interface TextEncoderCommon {
  readonly encoding: string;
}

interface TextEncoderEncodeIntoResult {
  read: number;
  written: number;
}

interface TextDecoder extends TextDecoderCommon {
  decode(input: BufferSource): string;
}

interface TextDecoderCommon {
  readonly encoding: string;
  readonly fatal: boolean;
  readonly ignoreBOM: boolean;
}

type BufferSource = ArrayBufferView | ArrayBuffer;

interface TextDecoderOptions {
  fatal?: boolean;
}

interface Image extends EventTarget {
  src: string;
  readonly currentSrc: string;
  readonly complete: boolean;
  readonly naturalWidth: number;
  readonly naturalHeight: number;
  decode(): Promise<void>;
  onload: ((event: Event) => void) | null;
  onerror: ((event: Event | string) => void) | null;
}

interface AbortController {
  readonly signal: AbortSignal;
  abort(reason?: any): void;
}

interface DOMException extends Error {
  readonly code: number;
  readonly message: string;
  readonly name: string;
}

interface MessageChannel {
  readonly port1: MessagePort;
  readonly port2: MessagePort;
}

interface MessagePort {
  onmessage: ((event: MessageEvent) => any) | null;
  postMessage(message: any, transfer?: MessagePort[]): void;
  start(): void;
  close(): void;
}

interface MessageEvent<T = any> {
  readonly data: T;
  readonly ports: ReadonlyArray<MessagePort>;
}

interface WorkerGlobalScope {
  readonly location: Location;
}

interface Location {
  readonly href: string;
  readonly origin: string;
  readonly search: string;
}

interface DedicatedWorkerGlobalScope extends WorkerGlobalScope {
  onmessage: ((this: void, event: MessageEvent) => any) | null;
  postMessage(message: any, transfer?: MessagePort[]): void;
  close(): void;
}

interface Storage {
  readonly length: number;
  clear(): void;
  getItem(key: string): string | null;
  key(index: number): string | null;
  removeItem(key: string): void;
  setItem(key: string, value: string): void;
  [name: string]: any;
}

interface StorageEvent extends Event {
  readonly key: string | null;
  readonly newValue: string | null;
  readonly oldValue: string | null;
  readonly storageArea: Storage | null;
  readonly url: string;
  initStorageEvent(
    type: string,
    bubbles?: boolean,
    cancelable?: boolean,
    key?: string | null,
    oldValue?: string | null,
    newValue?: string | null,
    url?: string | URL,
    storageArea?: Storage | null,
  ): void;
}

interface Console {
  debug(...data: any[]): void;
  log(...data: any[]): void;
  info(...data: any[]): void;
  warn(...data: any[]): void;
  error(...data: any[]): void;
}

interface Performance {
  now(): DOMHighResTimeStamp;
  readonly timeOrigin: DOMHighResTimeStamp;
}

interface Element extends Node, Animatable {
  readonly __valdiElementBrand: never;
}

interface Node {}

interface Animatable {
  animate(keyframes: Keyframe[], options?: number | KeyframeAnimationOptions): Animation;
}

interface Keyframe {
  composite?: CompositeOperationOrAuto;
  easing?: string;
  offset?: number | null;
  [property: string]: string | number | null | undefined;
}

type CompositeOperationOrAuto = 'accumulate' | 'add' | 'auto' | 'replace';

interface KeyframeAnimationOptions extends KeyframeEffectOptions {}

interface KeyframeEffectOptions extends EffectTiming {
  composite?: CompositeOperation;
}

interface EffectTiming {
  duration?: number;
  delay?: number;
  easing?: string;
  fill?: FillMode;
}

type FillMode = 'auto' | 'backwards' | 'both' | 'forwards' | 'none';

type CompositeOperation = 'accumulate' | 'add' | 'replace';

interface Animation {
  cancel(): void;
  finish(): void;
  play(): void;
  pause(): void;
  currentTime: number | null;
  readonly playState: AnimationPlayState;
  readonly finished: Promise<Animation>;
  onfinish: ((this: Animation, ev: AnimationPlaybackEvent) => any) | null;
  oncancel: ((this: Animation, ev: AnimationPlaybackEvent) => any) | null;
}

type AnimationPlayState = 'finished' | 'idle' | 'paused' | 'running';

interface AnimationPlaybackEvent extends Event {
  readonly currentTime: number | null;
  readonly timelineTime: number | null;
}

interface Document {}

interface DOMRectReadOnly {
  readonly x: number;
  readonly y: number;
  readonly width: number;
  readonly height: number;
  readonly top: number;
  readonly right: number;
  readonly bottom: number;
  readonly left: number;
  toJSON(): any;
}

interface ResizeObserver {
  observe(target: Element, options?: ResizeObserverOptions): void;
  unobserve(target: Element): void;
  disconnect(): void;
}

interface ResizeObserverOptions {
  box?: ResizeObserverBoxOptions;
}

type ResizeObserverBoxOptions = 'border-box' | 'content-box' | 'device-pixel-content-box';

interface ResizeObserverEntry {
  readonly target: Element;
  readonly contentRect: DOMRectReadOnly;
  readonly contentBoxSize: ReadonlyArray<ResizeObserverSize>;
  readonly borderBoxSize: ReadonlyArray<ResizeObserverSize>;
  readonly devicePixelContentBoxSize: ReadonlyArray<ResizeObserverSize>;
}

interface ResizeObserverSize {
  readonly inlineSize: number;
  readonly blockSize: number;
}

interface IntersectionObserver {
  readonly root: Element | Document | null;
  readonly rootMargin: string;
  readonly scrollMargin: string;
  readonly thresholds: ReadonlyArray<number>;
  observe(target: Element): void;
  unobserve(target: Element): void;
  disconnect(): void;
  takeRecords(): IntersectionObserverEntry[];
}

interface IntersectionObserverEntry {
  readonly target: Element;
  readonly time: DOMHighResTimeStamp;
  readonly rootBounds: DOMRectReadOnly | null;
  readonly boundingClientRect: DOMRectReadOnly;
  readonly intersectionRect: DOMRectReadOnly;
  readonly isIntersecting: boolean;
  readonly intersectionRatio: number;
}

interface IntersectionObserverInit {
  root?: Element | Document | null;
  rootMargin?: string;
  scrollMargin?: string;
  threshold?: number | number[];
}

interface Crypto {
  getRandomValues<T extends ArrayBufferView | null>(array: T): T;
  randomUUID(): `${string}-${string}-${string}-${string}-${string}`;
  readonly subtle: SubtleCrypto;
}

interface SubtleCrypto {
  digest(algorithm: AlgorithmIdentifier, data: BufferSource): Promise<ArrayBuffer>;
}

type AlgorithmIdentifier = Algorithm | string;

interface Algorithm {
  name: string;
}

interface NodeList {
  readonly length: number;
  [index: number]: Node;
  item(index: number): Node | null;
  forEach(callbackfn: (value: Node, key: number, parent: NodeList) => void, thisArg?: any): void;
  [Symbol.iterator](): IterableIterator<Node>;
  entries(): IterableIterator<[number, Node]>;
  keys(): IterableIterator<number>;
  values(): IterableIterator<Node>;
}

interface MutationObserver {
  observe(target: Node, options?: MutationObserverInit): void;
  disconnect(): void;
  takeRecords(): MutationRecord[];
}

interface MutationObserverInit {
  attributeFilter?: string[];
  attributes?: boolean;
  characterData?: boolean;
  childList?: boolean;
  subtree?: boolean;
}

interface MutationRecord {
  readonly type: MutationRecordType;
  readonly target: Node;
  readonly addedNodes: NodeList;
  readonly removedNodes: NodeList;
  readonly previousSibling: Node | null;
  readonly nextSibling: Node | null;
  readonly attributeName: string | null;
  readonly attributeNamespace: string | null;
}

type MutationRecordType = 'attributes' | 'characterData' | 'childList';

type HeadersInit = [string, string][] | Record<string, string> | Headers;

type RequestInfo = Request | string;

interface RequestInit {
  body?: BodyInit | null;
  cache?: RequestCache;
  credentials?: RequestCredentials;
  headers?: HeadersInit;
  integrity?: string;
  keepalive?: boolean;
  method?: string;
  mode?: RequestMode;
  redirect?: RequestRedirect;
  referrer?: string;
  referrerPolicy?: ReferrerPolicy;
  signal?: AbortSignal | null;
  window?: null;
}

type BodyInit = ReadableStream | XMLHttpRequestBodyInit;

type XMLHttpRequestBodyInit = Blob | BufferSource | FormData | URLSearchParams | string;

interface ResponseInit {
  headers?: HeadersInit;
  status?: number;
  statusText?: string;
}

type BlobPart = BufferSource | Blob | string;

interface BlobPropertyBag {
  endings?: EndingType;
  type?: string;
}

type EndingType = 'native' | 'transparent';

interface FilePropertyBag extends BlobPropertyBag {
  lastModified?: number;
}

interface UnderlyingByteSource {
  autoAllocateChunkSize?: number;
  cancel?: UnderlyingSourceCancelCallback;
  pull?: (controller: ReadableByteStreamController) => void | PromiseLike<void>;
  start?: (controller: ReadableByteStreamController) => any;
  type: 'bytes';
}

interface UnderlyingSourceCancelCallback {
  (reason?: any): void | PromiseLike<void>;
}

interface UnderlyingDefaultSource<R = any> {
  cancel?: UnderlyingSourceCancelCallback;
  pull?: (controller: ReadableStreamDefaultController<R>) => void | PromiseLike<void>;
  start?: (controller: ReadableStreamDefaultController<R>) => any;
  type?: undefined;
}

interface UnderlyingSource<R = any> {
  autoAllocateChunkSize?: number;
  cancel?: UnderlyingSourceCancelCallback;
  pull?: UnderlyingSourcePullCallback<R>;
  start?: UnderlyingSourceStartCallback<R>;
  type?: ReadableStreamType;
}

interface UnderlyingSourcePullCallback<R> {
  (controller: ReadableStreamController<R>): void | PromiseLike<void>;
}

type ReadableStreamController<T> = ReadableStreamDefaultController<T> | ReadableByteStreamController;

interface UnderlyingSourceStartCallback<R> {
  (controller: ReadableStreamController<R>): any;
}

type ReadableStreamType = 'bytes';

interface UnderlyingSink<W = any> {
  abort?: UnderlyingSinkAbortCallback;
  close?: UnderlyingSinkCloseCallback;
  start?: UnderlyingSinkStartCallback;
  type?: undefined;
  write?: UnderlyingSinkWriteCallback<W>;
}

interface UnderlyingSinkAbortCallback {
  (reason?: any): void | PromiseLike<void>;
}

interface UnderlyingSinkCloseCallback {
  (): void | PromiseLike<void>;
}

interface UnderlyingSinkStartCallback {
  (controller: WritableStreamDefaultController): any;
}

interface UnderlyingSinkWriteCallback<W> {
  (chunk: W, controller: WritableStreamDefaultController): void | PromiseLike<void>;
}

interface Transformer<I = any, O = any> {
  flush?: TransformerFlushCallback<O>;
  readableType?: undefined;
  start?: TransformerStartCallback<O>;
  transform?: TransformerTransformCallback<I, O>;
  writableType?: undefined;
}

interface TransformerFlushCallback<O> {
  (controller: TransformStreamDefaultController<O>): void | PromiseLike<void>;
}

interface TransformerStartCallback<O> {
  (controller: TransformStreamDefaultController<O>): any;
}

interface TransformerTransformCallback<I, O> {
  (chunk: I, controller: TransformStreamDefaultController<O>): void | PromiseLike<void>;
}

interface QueuingStrategyInit {
  highWaterMark: number;
}

interface EventInit {
  bubbles?: boolean;
  cancelable?: boolean;
  composed?: boolean;
}

interface StorageEventInit extends EventInit {
  key?: string | null;
  newValue?: string | null;
  oldValue?: string | null;
  storageArea?: Storage | null;
  url?: string;
}

interface VoidFunction {
  (): void;
}

interface FrameRequestCallback {
  (time: DOMHighResTimeStamp): void;
}

interface MediaQueryListEventInit extends EventInit {
  matches?: boolean;
  media?: string;
}

interface ResizeObserverCallback {
  (entries: ResizeObserverEntry[], observer: ResizeObserver): void;
}

interface IntersectionObserverCallback {
  (entries: IntersectionObserverEntry[], observer: IntersectionObserver): void;
}

interface MutationCallback {
  (mutations: MutationRecord[], observer: MutationObserver): void;
}

declare var URL: {
  prototype: URL;
  new (url: string | URL, base?: string | URL): URL;
  canParse(url: string | URL, base?: string): boolean;
  createObjectURL(obj: Blob): string;
  revokeObjectURL(url: string): void;
};

declare var URLSearchParams: {
  prototype: URLSearchParams;
  new (init?: string[][] | Record<string, string> | string | URLSearchParams): URLSearchParams;
};

declare var Headers: {
  prototype: Headers;
  new (init?: HeadersInit): Headers;
};

declare var Request: {
  prototype: Request;
  new (input: RequestInfo | URL, init?: RequestInit): Request;
};

declare var Response: {
  prototype: Response;
  new (body?: BodyInit | null, init?: ResponseInit): Response;
  error(): Response;
  json(data: any, init?: ResponseInit): Response;
  redirect(url: string | URL, status?: number): Response;
};

declare var Blob: {
  prototype: Blob;
  new (blobParts?: BlobPart[], options?: BlobPropertyBag): Blob;
};

declare var File: {
  prototype: File;
  new (fileBits: BlobPart[], fileName: string, options?: FilePropertyBag): File;
};

declare var FormData: {
  prototype: FormData;
  new (): FormData;
};

declare var ReadableStream: {
  prototype: ReadableStream;
  new (
    underlyingSource: UnderlyingByteSource,
    strategy?: {
      highWaterMark?: number;
    },
  ): ReadableStream<Uint8Array>;
  new <R = any>(underlyingSource: UnderlyingDefaultSource<R>, strategy?: QueuingStrategy<R>): ReadableStream<R>;
  new <R = any>(underlyingSource?: UnderlyingSource<R>, strategy?: QueuingStrategy<R>): ReadableStream<R>;
};

declare var ReadableByteStreamController: {
  prototype: ReadableByteStreamController;
} & Function;

declare var ReadableStreamBYOBReader: {
  prototype: ReadableStreamBYOBReader;
  new (stream: ReadableStream): ReadableStreamBYOBReader;
};

declare var ReadableStreamBYOBRequest: {
  prototype: ReadableStreamBYOBRequest;
} & Function;

declare var ReadableStreamDefaultController: {
  prototype: ReadableStreamDefaultController;
} & Function;

declare var ReadableStreamDefaultReader: {
  prototype: ReadableStreamDefaultReader;
  new <R = any>(stream: ReadableStream<R>): ReadableStreamDefaultReader<R>;
};

declare var WritableStream: {
  prototype: WritableStream;
  new <W = any>(underlyingSink?: UnderlyingSink<W>, strategy?: QueuingStrategy<W>): WritableStream<W>;
};

declare var WritableStreamDefaultController: {
  prototype: WritableStreamDefaultController;
} & Function;

declare var WritableStreamDefaultWriter: {
  prototype: WritableStreamDefaultWriter;
  new <W = any>(stream: WritableStream<W>): WritableStreamDefaultWriter<W>;
};

declare var TransformStream: {
  prototype: TransformStream;
  new <I = any, O = any>(
    transformer?: Transformer<I, O>,
    writableStrategy?: QueuingStrategy<I>,
    readableStrategy?: QueuingStrategy<O>,
  ): TransformStream<I, O>;
};

declare var TransformStreamDefaultController: {
  prototype: TransformStreamDefaultController;
} & Function;

declare var ByteLengthQueuingStrategy: {
  prototype: ByteLengthQueuingStrategy;
  new (init: QueuingStrategyInit): ByteLengthQueuingStrategy;
};

declare var CountQueuingStrategy: {
  prototype: CountQueuingStrategy;
  new (init: QueuingStrategyInit): CountQueuingStrategy;
};

declare var TextEncoder: {
  prototype: TextEncoder;
  new (): TextEncoder;
};

declare var TextDecoder: {
  prototype: TextDecoder;
  new (label?: 'utf-8' | 'utf8' | 'utf-16', options?: TextDecoderOptions): TextDecoder;
};

declare var Image: {
  new (): Image;
};

declare var Event: {
  prototype: Event;
  new (type: string, eventInitDict?: EventInit): Event;
};

declare var EventTarget: {
  prototype: EventTarget;
  new (): EventTarget;
};

declare var AbortController: {
  prototype: AbortController;
  new (): AbortController;
};

declare var AbortSignal: {
  prototype: AbortSignal;
  abort(reason?: any): AbortSignal;
  timeout(milliseconds: number): AbortSignal;
  any(signals: AbortSignal[]): AbortSignal;
} & Function;

declare var DOMException: {
  prototype: DOMException;
  new (message?: string, name?: string): DOMException;
};

declare var MessageChannel: {
  prototype: MessageChannel;
  new (): MessageChannel;
};

declare var MessagePort: {
  prototype: MessagePort;
} & Function;

declare var onmessage: ((this: void, event: MessageEvent) => any) | null;

declare function postMessage(message: any, transfer?: MessagePort[]): void;

declare function close(): void;

declare var Location: {
  prototype: Location;
} & Function;

declare var location: Location;

declare var Storage: {
  prototype: Storage;
} & Function;

declare var StorageEvent: {
  prototype: StorageEvent;
  new (type: string, eventInitDict?: StorageEventInit): StorageEvent;
};

declare var localStorage: Storage;

declare var sessionStorage: Storage;

declare function addEventListener(
  type: 'message',
  listener: (this: typeof globalThis, event: MessageEvent & Event) => void,
  options?: boolean | AddEventListenerOptions,
): void;

declare function addEventListener(
  type: 'storage',
  listener: (this: typeof globalThis, event: StorageEvent) => void,
  options?: boolean | AddEventListenerOptions,
): void;

declare function addEventListener(
  type: 'message' | 'storage',
  listener: EventListenerOrEventListenerObject | null,
  options?: boolean | AddEventListenerOptions,
): void;

declare function removeEventListener(
  type: 'message',
  listener: (this: typeof globalThis, event: MessageEvent & Event) => void,
  options?: boolean | EventListenerOptions,
): void;

declare function removeEventListener(
  type: 'storage',
  listener: (this: typeof globalThis, event: StorageEvent) => void,
  options?: boolean | EventListenerOptions,
): void;

declare function removeEventListener(
  type: 'message' | 'storage',
  listener: EventListenerOrEventListenerObject | null,
  options?: boolean | EventListenerOptions,
): void;

declare function dispatchEvent(event: Event): boolean;

declare var console: Console;

declare var performance: Performance;

declare function fetch(input: RequestInfo | URL, init?: RequestInit): Promise<Response>;

declare function queueMicrotask(callback: VoidFunction): void;

declare function structuredClone<T>(value: T): T;

declare function requestAnimationFrame(callback: FrameRequestCallback): number;

declare function matchMedia(query: string): MediaQueryList;

declare var MediaQueryListEvent: {
  prototype: MediaQueryListEvent;
  new (type: string, eventInitDict?: MediaQueryListEventInit): MediaQueryListEvent;
};

declare function cancelAnimationFrame(handle: number): void;

declare function clearTimeout(id: number | undefined): void;

declare function clearInterval(id: number | undefined): void;

declare function setTimeout(handler: (...args: any[]) => void, timeout?: number, ...args: any[]): number;

declare function setInterval(handler: (...args: any[]) => void, timeout?: number, ...args: any[]): number;

declare var ResizeObserver: {
  prototype: ResizeObserver;
  new (callback: ResizeObserverCallback): ResizeObserver;
};

declare var IntersectionObserver: {
  prototype: IntersectionObserver;
  new (callback: IntersectionObserverCallback, options?: IntersectionObserverInit): IntersectionObserver;
};

declare var crypto: Crypto;

declare function atob(data: string): string;

declare var MutationObserver: {
  prototype: MutationObserver;
  new (callback: MutationCallback): MutationObserver;
};

declare function btoa(data: string): string;

interface PositionObserverEntry {
  readonly target: Element;
  readonly boundingClientRect: DOMRectReadOnly;
}

interface PositionObserver {
  observe(target: Element): void;
  unobserve(target: Element): void;
  disconnect(): void;
}

type PositionObserverCallback = (entries: PositionObserverEntry[], observer: PositionObserver) => void;

interface PositionObserverConstructor {
  readonly prototype: PositionObserver;
  new (callback: PositionObserverCallback): PositionObserver;
}

interface FocusGroupAttributes {
  focusgroup?: string;
  focusgroupstart?: string;
}

declare var PositionObserver: PositionObserverConstructor;
