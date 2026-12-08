package com.snap.valdi.views

import android.text.Spannable
import android.text.style.AlignmentSpan
import android.text.style.BackgroundColorSpan
import android.text.style.ForegroundColorSpan
import android.text.style.StrikethroughSpan
import android.text.style.UnderlineSpan
import com.snap.valdi.attributes.impl.richtext.AnimatedTextReplacementSpan
import com.snap.valdi.attributes.impl.richtext.CustomTypefaceSpan
import com.snap.valdi.attributes.impl.richtext.InvisibleForegroundColorSpan
import com.snap.valdi.attributes.impl.richtext.InvisibleReplacementSpan
import com.snap.valdi.attributes.impl.richtext.OutlineReplacementSpan
import com.snap.valdi.attributes.impl.richtext.TextSizeSpan
import java.util.Collections
import java.util.IdentityHashMap

/**
 * Makes the spans of a live spannable match a target spannable while keeping spans that already
 * render identically, so a layout that only needs a redraw is not reflowed.
 */
object SpanReconciler {
    /**
     * Applies the spans of [target] to [live]. Spans of [live] that are equivalent to a span of
     * [target] at the same range are kept, spans of a class that [target] also uses are removed
     * when they are not kept, and the remaining spans of [target] are added.
     *
     * Returns true when at least one span was kept, so the caller knows a redraw is still needed.
     */
    fun reconcile(live: Spannable, target: Spannable): Boolean {
        val newSpans = target.getSpans(0, target.length, Object::class.java)
        val oldSpans = live.getSpans(0, target.length, Object::class.java)

        // Most per-glyph spans are UpdateLayout (MetricAffecting/Replacement), so every
        // remove/re-add reflows the whole layout. Per animation frame that is one reflow per
        // span, so keep spans that already render identically at the same range and redraw.
        // Allocating this map and the SpanRange keys per frame is still far cheaper than the
        // per-span layout reflow it avoids; pooling the SpanRange objects would be a further win.
        val oldSpansByRange = HashMap<SpanRange, MutableList<Any>>()
        oldSpans.forEach { span ->
            val range = SpanRange(span.javaClass, live.getSpanStart(span), live.getSpanEnd(span), live.getSpanFlags(span))
            oldSpansByRange.getOrPut(range) { ArrayList(1) }.add(span)
        }
        val keptOldSpans = Collections.newSetFromMap(IdentityHashMap<Any, Boolean>())
        val keptNewSpans = Collections.newSetFromMap(IdentityHashMap<Any, Boolean>())
        newSpans.forEach { span ->
            val range = SpanRange(span.javaClass, target.getSpanStart(span), target.getSpanEnd(span), target.getSpanFlags(span))
            val match = oldSpansByRange[range]?.firstOrNull { it !in keptOldSpans && isEquivalentSpan(it, span) }
            if (match != null) {
                keptOldSpans.add(match)
                keptNewSpans.add(span)
            }
        }

        // When calling `setSpan` we first remove existing spans if their types are present.
        oldSpans.forEach { span ->
            if (span in keptOldSpans) {
                return@forEach
            }
            val isInNewSpans = newSpans.find { newSpan ->
                newSpan::class == span::class
            }
            if (isInNewSpans != null) {
                live.removeSpan(span)
            }
        }

        // apply new spans
        newSpans.forEach { span ->
            if (span in keptNewSpans) {
                return@forEach
            }
            live.setSpan(
                span,
                target.getSpanStart(span),
                target.getSpanEnd(span),
                target.getSpanFlags(span),
            )
        }
        return keptNewSpans.isNotEmpty()
    }

    private data class SpanRange(val type: Class<*>, val start: Int, val end: Int, val flags: Int)

    private fun isEquivalentSpan(old: Any, new: Any): Boolean = when {
        old === new -> true
        old.javaClass != new.javaClass -> false
        old is AnimatedTextReplacementSpan -> old.isEquivalentTo(new as AnimatedTextReplacementSpan)
        old is AlignmentSpan.Standard -> old.alignment == (new as AlignmentSpan.Standard).alignment
        old is BackgroundColorSpan -> old.backgroundColor == (new as BackgroundColorSpan).backgroundColor
        old is ForegroundColorSpan -> old.foregroundColor == (new as ForegroundColorSpan).foregroundColor
        // These spans carry no state, so the same class at the same range is always equivalent.
        // If one of them gains a field, compare it here or stale spans will be kept.
        old is UnderlineSpan || old is StrikethroughSpan -> true
        old is TextSizeSpan -> old.isEquivalentTo(new as TextSizeSpan)
        old is OutlineReplacementSpan -> old.isEquivalentTo(new as OutlineReplacementSpan)
        old is CustomTypefaceSpan -> old.typeface == (new as CustomTypefaceSpan).typeface
        old is InvisibleReplacementSpan || old is InvisibleForegroundColorSpan -> true
        // Unknown span types are never reused, so a new span class is always re-added until it is listed above.
        else -> false
    }
}
