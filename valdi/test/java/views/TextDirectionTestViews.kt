package com.snap.valdi.views

import android.content.Context
import android.graphics.Typeface
import android.text.TextDirectionHeuristic
import android.widget.TextView
import com.snap.valdi.attributes.AttributesBindingContext
import com.snap.valdi.attributes.impl.AbstractTextViewAttributesBinder
import com.snap.valdi.attributes.impl.fonts.FontManager
import com.snap.valdi.attributes.impl.fonts.TypefaceResLoader
import com.snap.valdi.attributes.impl.richtext.FontAttributes
import com.snap.valdi.attributes.impl.richtext.TextViewHelper
import com.snap.valdi.logger.Logger

internal object NoopTestLogger : Logger {
    override fun log(level: Int, message: String?) = Unit
    override fun log(level: Int, err: Throwable?, message: String?) = Unit
}

/**
 * Stands in for a host-app text view such as ComposerSnapTextView: a TextView that is its own
 * binding view and resolves its heuristic through [TextViewUtils], not a ValdiTextView.
 */
internal class TextDirectionHostView(context: Context) : TextView(context), ValdiTextBindableView {
    override val bindingTextView: TextView
        get() = this

    override fun getOrCreateTextViewHelper(
        fontManager: FontManager,
        defaultAttributes: FontAttributes,
        valueAttributeId: Int,
        logger: Logger,
    ): TextViewHelper = throw UnsupportedOperationException("not needed for textDirection")

    override fun getTextDirectionHeuristic(): TextDirectionHeuristic =
        TextViewUtils.resolveTextDirectionHeuristic(super.getTextDirectionHeuristic())
}

internal class TextDirectionHostBinder(context: Context) : AbstractTextViewAttributesBinder<TextDirectionHostView>(
    context,
    FontManager(context, object : TypefaceResLoader {
        override fun loadTypeface(context: Context, resId: Int): Typeface = Typeface.DEFAULT
    }),
    FontAttributes.default,
    NoopTestLogger,
) {
    override val viewClass: Class<TextDirectionHostView>
        get() = TextDirectionHostView::class.java

    override fun bindAttributes(attributesBindingContext: AttributesBindingContext<TextDirectionHostView>) {
        bindTextAttributes(attributesBindingContext)
        bindTextDirectionAttribute(attributesBindingContext)
    }
}
