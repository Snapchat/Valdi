package com.snap.valdi.utils

import android.graphics.Canvas
import android.graphics.Paint
import android.text.SpannableString
import android.text.Spanned
import android.text.TextDirectionHeuristics
import android.text.style.ReplacementSpan
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [28], manifest = Config.NONE)
internal class ReplacementAwareTextDirectionHeuristicTest {
    private val replacement = '\uFFFC'

    private class TestSpan : ReplacementSpan() {
        override fun getSize(paint: Paint, text: CharSequence?, start: Int, end: Int, fm: Paint.FontMetricsInt?) = 0
        override fun draw(canvas: Canvas, text: CharSequence?, start: Int, end: Int, x: Float, top: Int, y: Int, bottom: Int, paint: Paint) = Unit
    }

    private class OtherSpan : ReplacementSpan() {
        override fun getSize(paint: Paint, text: CharSequence?, start: Int, end: Int, fm: Paint.FontMetricsInt?) = 0
        override fun draw(canvas: Canvas, text: CharSequence?, start: Int, end: Int, x: Float, top: Int, y: Int, bottom: Int, paint: Paint) = Unit
    }

    // One scoped span per glyph, like animated text. Newlines stay plain, as StaticLayout keeps them.
    private fun animated(text: String, span: () -> Any = ::TestSpan): SpannableString =
        SpannableString(text).also { s ->
            text.forEachIndexed { i, c ->
                if (c != '\n') s.setSpan(span(), i, i + 1, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
            }
        }

    private fun heuristic(text: CharSequence) = heuristic { text }

    private fun heuristic(provider: () -> CharSequence?) =
        ReplacementAwareTextDirectionHeuristic(TextDirectionHeuristics.FIRSTSTRONG_RTL, spanType = TestSpan::class.java, textProvider = provider)

    private fun replaced(text: String) = CharArray(text.length) { if (text[it] == '\n') '\n' else replacement }

    @Test
    fun `all-replacement latin paragraph resolves to LTR in an RTL default`() {
        val text = "Thank you so much"
        val buffer = replaced(text)

        assertTrue(TextDirectionHeuristics.FIRSTSTRONG_RTL.isRtl(buffer, 0, buffer.size))
        assertFalse(heuristic(animated(text)).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `all-replacement arabic paragraph resolves to RTL`() {
        val text = "شكرا جزيلا"
        val buffer = replaced(text)

        assertTrue(heuristic(animated(text)).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `buffer without replacement characters defers to the delegate`() {
        val buffer = "hello".toCharArray()

        assertFalse(heuristic(animated("hello")).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `each paragraph resolves from its own text`() {
        val text = "Hello\nمرحبا"
        val heuristic = heuristic(animated(text))
        val first = replaced("Hello\n")
        val second = replaced("مرحبا")

        assertFalse(heuristic.isRtl(first, 0, first.size))
        assertTrue(heuristic.isRtl(second, 0, second.size))
    }

    @Test
    fun `partially replaced paragraph matches against the real characters`() {
        val text = SpannableString("ab مرحبا").also {
            it.setSpan(TestSpan(), 0, 1, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
            it.setSpan(TestSpan(), 1, 2, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
        }
        val buffer = text.toString().toCharArray().also { it[0] = replacement; it[1] = replacement }

        assertFalse(heuristic(text).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `unmatched replacement paragraph falls back to the delegate`() {
        val buffer = replaced("something else")

        assertTrue(heuristic(animated("unrelated")).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `replaced paragraphs use the content heuristic even when the delegate ignores content`() {
        val text = "Thank you"
        val buffer = replaced(text)
        val heuristic = ReplacementAwareTextDirectionHeuristic(
            TextDirectionHeuristics.RTL,
            TextDirectionHeuristics.FIRSTSTRONG_RTL,
            TestSpan::class.java
        ) { animated(text) }

        assertFalse(heuristic.isRtl(buffer, 0, buffer.size))
        assertTrue(heuristic.isRtl(text.toCharArray(), 0, text.length))
    }

    @Test
    fun `trailing newline on the last paragraph is part of the analysed paragraph`() {
        val text = "Thanks\n"
        val buffer = replaced(text)

        assertFalse(heuristic(animated(text)).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `empty text falls back to the delegate`() {
        val buffer = replaced("abc")

        assertTrue(heuristic(animated("")).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `null text falls back to the delegate`() {
        val buffer = replaced("abc")
        val heuristic = heuristic { null }

        assertTrue(heuristic.isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `paragraph at a non-zero offset in the buffer is resolved`() {
        val text = "Hello\nمرحبا"
        val buffer = CharArray(12) { replacement }

        assertTrue(heuristic(animated(text)).isRtl(buffer, 6, 5))
        assertFalse(heuristic(animated("Hello\nworld")).isRtl(buffer, 6, 5))
    }

    @Test
    fun `genuine object replacement character in the text still resolves from the neighbours`() {
        val text = "ab\uFFFCcd"
        val buffer = replaced(text)

        assertFalse(heuristic(animated(text)).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `char sequence overload without replacement characters defers to the delegate`() {
        assertFalse(heuristic(animated("Thanks")).isRtl("Thanks" as CharSequence, 0, 6))
        assertTrue(heuristic(animated("مرحبا")).isRtl("مرحبا" as CharSequence, 0, 5))
    }

    @Test
    fun `char sequence overload with replacement characters resolves from the real text`() {
        val text = "Thanks"
        val buffer = String(replaced(text))

        assertFalse(heuristic(animated(text)).isRtl(buffer as CharSequence, 0, buffer.length))
    }

    @Test
    fun `multi-character replacement span with zero-width filler resolves from the real text`() {
        val text = SpannableString("Thanks").also { it.setSpan(TestSpan(), 0, 6, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE) }
        val buffer = CharArray(6) { '\uFEFF' }.also { it[0] = replacement }

        assertFalse(heuristic(text).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `replacement characters not covered by a scoped span fall back to the delegate`() {
        val text = animated("Thanks") { OtherSpan() }
        val plain = "Thanks"
        val buffer = replaced(plain)

        assertTrue(heuristic(text).isRtl(buffer, 0, buffer.size))
        assertTrue(heuristic(plain).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `later animated paragraph is not matched against an earlier equal-length plain paragraph`() {
        val text = SpannableString("Hello\nمرحبا\n").also {
            for (i in 6 until 11) it.setSpan(TestSpan(), i, i + 1, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
        }
        val buffer = replaced("مرحبا\n").also { it[5] = '\n' }

        assertTrue(heuristic(text).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `equal-length paragraphs that disagree fall back to the delegate`() {
        val text = animated("Hello\nمرحبا\n")
        val buffer = replaced("Hello\n")

        // Out-of-order or repeated queries cannot be told apart, so neither is guessed.
        assertTrue(heuristic(text).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `equal-length paragraphs that agree resolve from their text`() {
        val text = animated("Hello\nWorld\n")
        val buffer = replaced("Hello\n")

        assertFalse(heuristic(text).isRtl(buffer, 0, buffer.size))
    }

    @Test
    fun `a changed text is resolved from the new content`() {
        var text = animated("Hello")
        val heuristic = heuristic { text }
        val buffer = replaced("Hello")

        assertFalse(heuristic.isRtl(buffer, 0, buffer.size))
        text = animated("مرحبا")
        assertTrue(heuristic.isRtl(buffer, 0, buffer.size))
    }
}
