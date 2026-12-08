package com.snap.valdi

import com.snap.valdi.snapdrawing.SnapDrawingOptions
import com.snap.valdi.utils.QoSClass
import com.snapchat.client.valdi_core.JavaScriptEngineType;

// Values of 0 means use default
data class ValdiTweaks(
        val javaScriptEngineType: JavaScriptEngineType = JavaScriptEngineType.AUTO,
        val maxJsStackSize: Int = 0,
        val maxJsStackSizePercentToNative: Int = 0,
        val disableBoxShadow: Boolean = false,
        val disableAnimations: Boolean = false,
        val disableSlowClipping: Boolean = false,
        val useNativeHandlersManager: Boolean = false,
        val forceDarkMode: Boolean = false,
        val maxImageCacheSizeInBytes : Long = 0,
        val enableSkia: Boolean = false,
        val enableLeakTracker: Boolean = false,
        val debugTouchEvents: Boolean = false,
        val keepDebuggerServiceOnPause: Boolean = false,
        val fatalExceptionSleepTimeBeforeRethrowing: Long? = null,
        val disableLegacyMeasureBehavior: Boolean = false,
        val renderBackend: RenderBackend = RenderBackend.DEFAULT,
        val snapDrawingOptions: SnapDrawingOptions = SnapDrawingOptions(),
        val jsThreadQoS: QoSClass = QoSClass.MAX,
        val isTestEnvironment: Boolean = false,
        val anrTimeoutMs: Int = 0,
        val enableKeychainEncryptorBypass: Boolean = false,
        /**
         * Whether to enable a Device specific workaround that disables hardware acceleration
         * on large views when the app goes to background. This is to workaround a crash that occurs
         * on some devices.
         */
         val enableHardwareLayerWorkaround: Boolean = false,
         val maxViewOperationsProcessingTimeMs: Int = 0,
         val disableHitTestSyncDeadline: Boolean = false,
         val enableLayoutInvalidationRetry: Boolean = false,
         val enableLayoutSpecsCaching: Boolean = false,
         val enableTextAlignmentForRTL: Boolean = true,
         val updatePointScaleOnResume: Boolean = false,
         /**
          * When true, reverts [TouchDispatcher.hitTest] to the legacy behavior that builds the
          * screen-space rect from `getLocationOnScreen(0,0) + view.width/height` without mapping
          * all four corners through the parent-transform chain. Use as an escape hatch if the
          * transform-aware hit-test causes regressions.
         */
         val disableTransformAwareHitTest: Boolean = false,
         /**
          * When true, clearing the Valdi `selection` attribute does not move the caret (matches iOS).
          * When false, legacy behavior resets the caret to index 0.
         */
         val editTextResetSelectionMatchesIos: Boolean = false,
         val enableAtomicInitialAutoRenderState: Boolean = false,
         /**
          * Deletes this build's module archive cache and keeps it off for the rest of the build. Set after a
          * startup crash-loop recovery: a corrupt cached module the runtime cannot detect would otherwise
          * crash every launch.
         */
         val disableModuleArchiveCacheForBuild: Boolean = false,
         /**
          * When true, a scroll view with `onPinch` pauses its drag while a second finger is down, resumes it
          * from the remaining finger, and ends the pinch when either finger lifts. When false (default),
          * scroll views behave as before: the drag keeps running during a pinch and the pinch ends only
          * when the last finger lifts. Needs the V2 pinch recognizer and the legacy touch dispatcher. A
          * pause is a full drag end: the scroll view runs `onDragEnding`, paging snap, overscroll
          * bounce-back and `onScrollEnd`, and the resume emits a fresh `onDragStart`, all within one touch.
         */
         val enableScrollPinchWhileDragging: Boolean = false,
         /**
          * When true, a text input requests layout on every text change so a sized-to-content input
          * re-measures and grows while typing. When false (default), typing keeps the legacy behavior.
         */
         val enableEditTextRelayout: Boolean = false,
         /**
          * When true, ValdiEditTextInput preserves equivalent spans across text updates instead of
          * removing and re-adding them, avoiding full DynamicLayout reflows for animated captions.
          * Defaults to false (legacy behavior) for rollback safety.
         */
         val enableAttributedTextSpanDiffing: Boolean = false,
         /**
          * When true, a paragraph made only of animated text ([com.snap.valdi.attributes.impl.richtext.AnimatedTextReplacementSpan])
          * resolves its direction from its real characters (first strong). Plain text and other replacement
          * spans, in labels and in the editor, resolve as before. When false (default), an animated paragraph
          * takes the locale default, so LTR text lays out reversed in an RTL locale.
         */
         val enableFirstStrongTextDirection: Boolean = false,
)
