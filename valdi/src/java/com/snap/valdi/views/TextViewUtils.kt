package com.snap.valdi.views

import android.text.TextDirectionHeuristic
import android.text.TextDirectionHeuristics
import android.text.TextUtils
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.TextView
import com.snap.valdi.exceptions.AttributeError
import com.snap.valdi.extensions.ViewUtils
import com.snap.valdi.utils.ValdiTextDirectionHeuristic

object TextViewUtils {

    /**
     * Configure the text view with default parameters so that it can measure correctly
     */
    fun configure(textView: TextView) {
        textView.apply {
            maxLines = 1
            ellipsize = TextUtils.TruncateAt.END
            includeFontPadding = false
            textDirection = View.TEXT_DIRECTION_LOCALE
            textAlignment = View.TEXT_ALIGNMENT_VIEW_START
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT
            )
        }
    }

    /**
     * Applies the label `textDirection` attribute. [owner] is the view the Valdi node is bound to and
     * [textView] the TextView that renders the text; they are the same view for host-app text views.
     * "layout" follows the node's resolved layout direction, which [ViewUtils.setIsRightToLeft] keeps
     * current.
     */
    fun applyTextDirection(owner: View, textView: TextView, value: String) {
        val explicitDirection = when (value) {
            "auto" -> View.TEXT_DIRECTION_LOCALE
            "ltr" -> View.TEXT_DIRECTION_LTR
            "rtl" -> View.TEXT_DIRECTION_RTL
            "layout" -> null
            else -> throw AttributeError("Invalid textDirection value: $value")
        }
        ViewUtils.setTextDirectionFollowsLayout(owner, explicitDirection == null)
        if (explicitDirection != null) {
            textView.textDirection = explicitDirection
        } else {
            applyLayoutTextDirection(textView, ViewUtils.isRightToLeft(owner))
        }
    }

    fun resetTextDirection(owner: View, textView: TextView) {
        ViewUtils.setTextDirectionFollowsLayout(owner, false)
        textView.textDirection = View.TEXT_DIRECTION_LOCALE
    }

    fun applyLayoutTextDirection(textView: TextView, isRightToLeft: Boolean) {
        textView.textDirection = if (isRightToLeft) View.TEXT_DIRECTION_RTL else View.TEXT_DIRECTION_LTR
    }

    fun isFirstStrongTextDirectionEnabled(view: View): Boolean {
        return ViewUtils.findValdiContext(view)?.runtimeOrNull?.manager?.tweaks?.enableFirstStrongTextDirection == true
    }

    fun resolveTextDirectionHeuristic(textDirectionHeuristic: TextDirectionHeuristic): TextDirectionHeuristic {
        return if (textDirectionHeuristic === TextDirectionHeuristics.LOCALE) {
            ValdiTextDirectionHeuristic
        } else {
            return textDirectionHeuristic
        }
    }

    fun resolveTextDirectionHeuristic(textView: TextView): TextDirectionHeuristic {
        return when (textView.textDirection) {
            View.TEXT_DIRECTION_ANY_RTL -> TextDirectionHeuristics.ANYRTL_LTR
            View.TEXT_DIRECTION_LTR -> TextDirectionHeuristics.LTR
            View.TEXT_DIRECTION_RTL -> TextDirectionHeuristics.RTL
            View.TEXT_DIRECTION_FIRST_STRONG_LTR -> TextDirectionHeuristics.FIRSTSTRONG_LTR
            View.TEXT_DIRECTION_FIRST_STRONG_RTL -> TextDirectionHeuristics.FIRSTSTRONG_RTL
            TextView.TEXT_DIRECTION_LOCALE -> ValdiTextDirectionHeuristic
            else -> ValdiTextDirectionHeuristic
        }
    }

    /**
     * Resolves the height measure spec for the given text view.
     * This will make sure the TextView measures like on iOS, with a height of 0 if no text is set.
     */
    fun resolveHeightMeasureSpec(textView: TextView, heightMeasureSpec: Int): Int {
        return if (textView.text.isNullOrEmpty() && View.MeasureSpec.getMode(heightMeasureSpec) != View.MeasureSpec.EXACTLY) {
            resolveEmptyTextHeightMeasureSpec(heightMeasureSpec)
        } else {
            heightMeasureSpec
        }
    }

    fun resolveEmptyTextHeightMeasureSpec(heightMeasureSpec: Int): Int {
        return if (View.MeasureSpec.getMode(heightMeasureSpec) != View.MeasureSpec.EXACTLY) {
            // iOS like behavior: When text is empty, label height should be zero.
            View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.EXACTLY)
        } else {
            heightMeasureSpec
        }
    }

}
