package com.snap.valdi.utils

import android.text.Spanned
import android.text.TextDirectionHeuristic
import android.text.TextDirectionHeuristics
import android.text.TextUtils
import android.view.View
import com.snap.valdi.attributes.impl.richtext.AnimatedTextReplacementSpan
import java.util.Locale

/**
 * TextDirectionHeuristic implementation that uses either FIRSTSTRONG_LTR or FIRSTSTRONG_RTL
 * depending the current locale. It thus takes in account the text content as well as the current
 * locale to resolve the text direction.
 */
object ValdiTextDirectionHeuristic : TextDirectionHeuristic {

    private var lastLocale: Locale? = null
    private var isLastLocaleRTL = false

    override fun isRtl(array: CharArray?, start: Int, count: Int): Boolean {
        return getInnerTextDirectionHeuristic().isRtl(array, start, count)
    }

    override fun isRtl(cs: CharSequence?, start: Int, count: Int): Boolean {
        return getInnerTextDirectionHeuristic().isRtl(cs, start, count)
    }

    private fun getInnerTextDirectionHeuristic(): TextDirectionHeuristic {
        return if (isCurrentLocaleRTL()) {
            TextDirectionHeuristics.FIRSTSTRONG_RTL
        } else {
            TextDirectionHeuristics.FIRSTSTRONG_LTR
        }
    }

    private fun isCurrentLocaleRTL(): Boolean {
        return synchronized(this) {
            val currentLocale = Locale.getDefault()
            if (currentLocale !== this.lastLocale) {
                val dir = TextUtils.getLayoutDirectionFromLocale(currentLocale)

                this.lastLocale = currentLocale
                this.isLastLocaleRTL = dir == View.LAYOUT_DIRECTION_RTL
            }

            this.isLastLocaleRTL
        }
    }
}

/**
 * StaticLayout analyses bidi on a copy of the text where every ReplacementSpan range is swapped for
 * U+FFFC (and U+FEFF for the rest of a multi-character span), which have no strong direction. A
 * paragraph made only of animated text (one [AnimatedTextReplacementSpan] per glyph) therefore
 * resolves to the locale default direction regardless of its content, and the whole line lays out
 * reversed in an RTL locale.
 *
 * This resolves the direction of such paragraphs from their real characters. It is scoped to
 * [spanType]: a replacement character only counts when a span of that type covers it in the real
 * text, so paragraphs with other replacement spans (images, mentions, outlines) and plain text keep
 * the [delegate] behavior.
 */
class ReplacementAwareTextDirectionHeuristic(
    val delegate: TextDirectionHeuristic,
    private val replacedTextDelegate: TextDirectionHeuristic = delegate,
    private val spanType: Class<*> = AnimatedTextReplacementSpan::class.java,
    private val textProvider: () -> CharSequence?
) : TextDirectionHeuristic {

    override fun isRtl(array: CharArray?, start: Int, count: Int): Boolean {
        if (array == null) {
            return delegate.isRtl(null as CharArray?, start, count)
        }
        if (!hasReplacementChars(array, start, count)) {
            return delegate.isRtl(array, start, count)
        }
        return resolveOriginalParagraph(array, start, count) ?: delegate.isRtl(array, start, count)
    }

    override fun isRtl(cs: CharSequence?, start: Int, count: Int): Boolean {
        if (cs == null) {
            return delegate.isRtl(null as CharSequence?, start, count)
        }
        if (!hasReplacementChars(cs, start, count)) {
            return delegate.isRtl(cs, start, count)
        }
        val chars = CharArray(count)
        TextUtils.getChars(cs, start, start + count, chars, 0)
        return isRtl(chars, 0, count)
    }

    private fun hasReplacementChars(array: CharArray, start: Int, count: Int): Boolean {
        for (i in start until start + count) {
            if (array[i] == OBJECT_REPLACEMENT_CHARACTER) {
                return true
            }
        }
        return false
    }

    private fun hasReplacementChars(cs: CharSequence, start: Int, count: Int): Boolean {
        for (i in start until start + count) {
            if (cs[i] == OBJECT_REPLACEMENT_CHARACTER) {
                return true
            }
        }
        return false
    }

    // An all-replacement buffer carries no content, so equal-length paragraphs cannot be told apart and
    // StaticLayout may query them out of order (maxLines, partial reflow). Resolve only when every
    // candidate agrees on the direction; otherwise keep the delegate result rather than guess.
    private fun resolveOriginalParagraph(array: CharArray, start: Int, count: Int): Boolean? {
        val text = textProvider() as? Spanned ?: return null
        val spans = text.getSpans(0, text.length, spanType)
        if (spans.isEmpty()) {
            return null
        }
        var result: Boolean? = null
        var paragraphStart = 0
        while (paragraphStart < text.length) {
            var paragraphEnd = paragraphStart
            while (paragraphEnd < text.length && text[paragraphEnd] != '\n') {
                paragraphEnd++
            }
            // StaticLayout includes the trailing newline in the paragraph it analyses.
            if (paragraphEnd < text.length) {
                paragraphEnd++
            }
            if (paragraphEnd - paragraphStart == count && matches(array, start, text, spans, paragraphStart, count)) {
                val rtl = replacedTextDelegate.isRtl(text, paragraphStart, count)
                if (result != null && result != rtl) {
                    return null
                }
                result = rtl
            }
            paragraphStart = paragraphEnd
        }
        return result
    }

    private fun matches(
        array: CharArray,
        start: Int,
        text: Spanned,
        spans: Array<out Any>,
        textStart: Int,
        count: Int
    ): Boolean {
        for (i in 0 until count) {
            val c = array[start + i]
            if (c == text[textStart + i]) {
                continue
            }
            // A replaced character only stands for the real one when a span of the scoped type covers it.
            val isReplacement = c == OBJECT_REPLACEMENT_CHARACTER || c == ZERO_WIDTH_NO_BREAK_SPACE
            if (!isReplacement || !isCovered(text, spans, textStart + i)) {
                return false
            }
        }
        return true
    }

    private fun isCovered(text: Spanned, spans: Array<out Any>, offset: Int): Boolean {
        for (span in spans) {
            if (text.getSpanStart(span) <= offset && offset < text.getSpanEnd(span)) {
                return true
            }
        }
        return false
    }

    private companion object {
        const val OBJECT_REPLACEMENT_CHARACTER = '\uFFFC'

        // StaticLayout fills the tail of a multi-character replacement span with this character.
        const val ZERO_WIDTH_NO_BREAK_SPACE = '\uFEFF'
    }
}
