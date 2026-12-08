package com.snap.valdi.views

import android.graphics.Color
import android.text.Layout
import android.text.Spannable
import android.text.SpannableStringBuilder
import android.text.TextPaint
import android.text.style.AlignmentSpan
import android.text.style.BackgroundColorSpan
import android.text.style.CharacterStyle
import android.text.style.ForegroundColorSpan
import android.text.style.UnderlineSpan
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotSame
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [28], manifest = Config.NONE)
class SpanReconcilerTest {
    private val flags = Spannable.SPAN_EXCLUSIVE_EXCLUSIVE

    private fun spannable(text: String = "hello world", vararg spans: Triple<Any, Int, Int>): SpannableStringBuilder {
        val result = SpannableStringBuilder(text)
        spans.forEach { (span, start, end) -> result.setSpan(span, start, end, flags) }
        return result
    }

    private inline fun <reified T> SpannableStringBuilder.spansOf(): List<T> =
        getSpans(0, length, T::class.java).toList()

    private class UnknownSpan : CharacterStyle() {
        override fun updateDrawState(tp: TextPaint) = Unit
    }

    @Test
    fun identicalSpanKeepsItsIdentityAndReportsKept() {
        val kept = ForegroundColorSpan(Color.RED)
        val live = spannable(spans = arrayOf(Triple(kept, 0, 5)))
        val target = spannable(spans = arrayOf(Triple(ForegroundColorSpan(Color.RED), 0, 5)))

        assertTrue(SpanReconciler.reconcile(live, target))

        val spans = live.spansOf<ForegroundColorSpan>()
        assertEquals(1, spans.size)
        assertSame(kept, spans.single())
    }

    @Test
    fun changedForegroundColorIsReplacedAndReportsNothingKept() {
        val old = ForegroundColorSpan(Color.RED)
        val replacement = ForegroundColorSpan(Color.BLUE)
        val live = spannable(spans = arrayOf(Triple(old, 0, 5)))
        val target = spannable(spans = arrayOf(Triple(replacement, 0, 5)))

        assertFalse(SpanReconciler.reconcile(live, target))

        val spans = live.spansOf<ForegroundColorSpan>()
        assertEquals(1, spans.size)
        assertSame(replacement, spans.single())
        assertNotSame(old, spans.single())
    }

    @Test
    fun changedBackgroundColorIsReplacedAndSameValueIsKept() {
        val oldBlue = BackgroundColorSpan(Color.BLUE)
        val oldYellow = BackgroundColorSpan(Color.YELLOW)
        val live = spannable(spans = arrayOf(Triple(oldBlue, 0, 5), Triple(oldYellow, 6, 11)))
        val newRed = BackgroundColorSpan(Color.RED)
        val target = spannable(
            spans = arrayOf(Triple(newRed, 0, 5), Triple(BackgroundColorSpan(Color.YELLOW), 6, 11)),
        )

        assertTrue(SpanReconciler.reconcile(live, target))

        val spans = live.spansOf<BackgroundColorSpan>()
        assertEquals(2, spans.size)
        assertTrue(spans.any { it === newRed })
        assertTrue(spans.any { it === oldYellow })
        assertFalse(spans.any { it === oldBlue })
    }

    @Test
    fun changedAlignmentIsReplacedAndSameValueIsKept() {
        val oldCenter = AlignmentSpan.Standard(Layout.Alignment.ALIGN_CENTER)
        val live = spannable(spans = arrayOf(Triple(oldCenter, 0, 11)))

        val sameValue = spannable(spans = arrayOf(Triple(AlignmentSpan.Standard(Layout.Alignment.ALIGN_CENTER), 0, 11)))
        assertTrue(SpanReconciler.reconcile(live, sameValue))
        assertSame(oldCenter, live.spansOf<AlignmentSpan.Standard>().single())

        val replacement = AlignmentSpan.Standard(Layout.Alignment.ALIGN_NORMAL)
        val changed = spannable(spans = arrayOf(Triple(replacement, 0, 11)))
        assertFalse(SpanReconciler.reconcile(live, changed))
        assertSame(replacement, live.spansOf<AlignmentSpan.Standard>().single())
    }

    @Test
    fun staleSpanOfAClassTheTargetStillUsesIsRemoved() {
        val keptRed = ForegroundColorSpan(Color.RED)
        val stale = ForegroundColorSpan(Color.GREEN)
        val live = spannable(spans = arrayOf(Triple(keptRed, 0, 5), Triple(stale, 6, 11)))
        val target = spannable(spans = arrayOf(Triple(ForegroundColorSpan(Color.RED), 0, 5)))

        assertTrue(SpanReconciler.reconcile(live, target))

        val spans = live.spansOf<ForegroundColorSpan>()
        assertEquals(1, spans.size)
        assertSame(keptRed, spans.single())
    }

    @Test
    fun sameValueAtADifferentRangeIsReplaced() {
        val old = ForegroundColorSpan(Color.RED)
        val replacement = ForegroundColorSpan(Color.RED)
        val live = spannable(spans = arrayOf(Triple(old, 0, 5)))
        val target = spannable(spans = arrayOf(Triple(replacement, 0, 3)))

        assertFalse(SpanReconciler.reconcile(live, target))

        assertSame(replacement, live.spansOf<ForegroundColorSpan>().single())
        assertEquals(3, live.getSpanEnd(replacement))
    }

    @Test
    fun mixedFrameKeepsUnchangedSpansAndReplacesChangedOnes() {
        val keptRed = ForegroundColorSpan(Color.RED)
        val oldBackground = BackgroundColorSpan(Color.YELLOW)
        val live = spannable(spans = arrayOf(Triple(keptRed, 0, 5), Triple(oldBackground, 0, 5)))
        val newBackground = BackgroundColorSpan(Color.BLUE)
        val target = spannable(
            spans = arrayOf(Triple(ForegroundColorSpan(Color.RED), 0, 5), Triple(newBackground, 0, 5)),
        )

        assertTrue(SpanReconciler.reconcile(live, target))

        assertSame(keptRed, live.spansOf<ForegroundColorSpan>().single())
        assertSame(newBackground, live.spansOf<BackgroundColorSpan>().single())
    }

    @Test
    fun statelessSpanIsKept() {
        val old = UnderlineSpan()
        val live = spannable(spans = arrayOf(Triple(old, 0, 5)))
        val target = spannable(spans = arrayOf(Triple(UnderlineSpan(), 0, 5)))

        assertTrue(SpanReconciler.reconcile(live, target))

        assertSame(old, live.spansOf<UnderlineSpan>().single())
    }

    @Test
    fun unknownSpanTypeIsAlwaysReplaced() {
        val old = UnknownSpan()
        val replacement = UnknownSpan()
        val live = spannable(spans = arrayOf(Triple(old, 0, 5)))
        val target = spannable(spans = arrayOf(Triple(replacement, 0, 5)))

        assertFalse(SpanReconciler.reconcile(live, target))

        assertSame(replacement, live.spansOf<UnknownSpan>().single())
    }

    @Test
    fun emptyTargetKeepsNothingAndLeavesOtherClassesAlone() {
        val old = ForegroundColorSpan(Color.RED)
        val live = spannable(spans = arrayOf(Triple(old, 0, 5)))
        val target = spannable()

        assertFalse(SpanReconciler.reconcile(live, target))

        assertSame(old, live.spansOf<ForegroundColorSpan>().single())
    }
}
