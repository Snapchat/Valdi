package com.snap.valdi.attributes.impl

import android.content.Context
import android.os.Build
import android.text.TextUtils
import android.view.View
import com.snap.valdi.attributes.AttributesBinder
import com.snap.valdi.attributes.AttributesBindingContext
import com.snap.valdi.attributes.conversions.ColorConversions
import com.snap.valdi.attributes.impl.animations.ValdiAnimator
import com.snap.valdi.attributes.impl.fonts.FontManager
import com.snap.valdi.attributes.impl.gradients.ValdiGradient
import com.snap.valdi.attributes.impl.richtext.CustomUnderlineStyle
import com.snap.valdi.attributes.impl.richtext.FontAttributes
import com.snap.valdi.attributes.impl.richtext.TextViewHelper
import com.snap.valdi.exceptions.AttributeError
import com.snap.valdi.logger.Logger
import com.snap.valdi.utils.CoordinateResolver
import com.snap.valdi.views.TextViewUtils
import com.snap.valdi.views.ValdiTextBindableView
import com.snapchat.client.valdi_core.AttributeType
import com.snapchat.client.valdi_core.CompositeAttributePart

/**
 * Shared attribute-binding logic for Android text controls: `value`, `fontAttributes`,
 * `textShadow`, `textOverflow`, and `textGradient`.
 *
 * Concrete binders target a specific view type [T] and call [bindTextAttributes] from their own
 * `bindAttributes`. The view exposes its editor TextView and TextViewHelper through
 * [ValdiTextBindableView], so this logic is written once regardless of whether the view *is* the
 * TextView (host-app font views) or *wraps* one (ValdiTextViewBase).
 */
abstract class AbstractTextViewAttributesBinder<T>(
    context: Context,
    protected val fontManager: FontManager,
    protected val defaultAttributes: FontAttributes,
    protected val logger: Logger,
) : AttributesBinder<T> where T : View, T : ValdiTextBindableView {

    protected val coordinateResolver = CoordinateResolver(context)
    protected var valueAttributeId = 0

    /** Overridable so tests can drive the unsupported path on any Robolectric SDK. */
    protected open val textShadowSupported: Boolean = isTextShadowSupported()

    companion object {
        val FONT_ATTRIBUTES_PARTS = arrayListOf(
            CompositeAttributePart("color", AttributeType.COLOR, true, false),
            CompositeAttributePart("textDecoration", AttributeType.STRING, true, false),
            CompositeAttributePart("textAlign", AttributeType.STRING, true, false),
            CompositeAttributePart("font", AttributeType.STRING, true, true),
            CompositeAttributePart("lineHeight", AttributeType.DOUBLE, true, true),
            CompositeAttributePart("lineHeightAbsolute", AttributeType.DOUBLE, true, true),
            CompositeAttributePart("numberOfLines", AttributeType.DOUBLE, true, true),
            CompositeAttributePart("letterSpacing", AttributeType.DOUBLE, true, true),
            CompositeAttributePart("adjustsFontSizeToFitWidth", AttributeType.BOOLEAN, true, false),
            CompositeAttributePart("minimumScaleFactor", AttributeType.DOUBLE, true, false),
            CompositeAttributePart("customUnderlineStyle", AttributeType.STRING, true, false),
        )

        /**
         * Whether `textShadow` can be rendered on the given API level. Through Android 6 (API 23)
         * hwui blurs TextView shadow layers with RenderScript, which segfaults on the RenderThread
         * on some devices, so text shadows are dropped there instead of drawn.
         */
        fun isTextShadowSupported(sdkInt: Int = Build.VERSION.SDK_INT): Boolean = sdkInt > Build.VERSION_CODES.M
    }

    protected fun getTextViewHelper(view: T): TextViewHelper {
        return view.getOrCreateTextViewHelper(fontManager, defaultAttributes, valueAttributeId, logger)
    }

    fun preprocessFontAttributes(values: Any?): Any {
        val valuesArray = values as? Array<*> ?: throw AttributeError("Expecting array for spannable string")

        val color = valuesArray[0] as? Long
        val textDecoration = valuesArray[1] as? String
        val textAlign = valuesArray[2] as? String
        val font = valuesArray[3] as? String
        val lineHeight = valuesArray[4] as? Double
        val lineHeightAbsolute = valuesArray[5] as? Double
        val numberOfLines = valuesArray[6] as? Double
        val letterSpacing = valuesArray[7] as? Double
        val adjustsFontSizeToFitWidth = valuesArray[8] as? Boolean
        val minimumScaleFactor = valuesArray[9] as? Double
        val customUnderlineStyle = when (val rawCustomUnderlineStyle = valuesArray[10]) {
            is CustomUnderlineStyle -> rawCustomUnderlineStyle
            is String -> CustomUnderlineStyle.parse(rawCustomUnderlineStyle)
            else -> null
        }

        val attributes = defaultAttributes.copy()
        if (color != null) {
            attributes.color = ColorConversions.fromRGBA(color)
        }
        if (textDecoration != null) {
            attributes.applyTextDecoration(textDecoration)
        }
        if (textAlign != null) {
            attributes.applyTextAlign(textAlign)
        }
        if (font != null) {
            attributes.applyFont(font)
        }

        attributes.lineHeight = lineHeight?.toFloat()
        attributes.lineHeightAbsolute = lineHeightAbsolute?.toFloat()
        attributes.numberOfLines = numberOfLines?.toInt()
        attributes.letterSpacing = letterSpacing?.toFloat()
        attributes.adjustsFontSizeToFitWidth = adjustsFontSizeToFitWidth
        attributes.minimumScaleFactor = minimumScaleFactor?.toFloat()
        attributes.customUnderlineStyle = customUnderlineStyle
        return attributes
    }

    fun preprocessCustomUnderlineStyle(value: Any?): Any {
        val styleString = value as? String ?: throw AttributeError("customUnderlineStyle must be a string")
        return CustomUnderlineStyle.parse(styleString)
    }

    fun applyFontAttributes(view: T, value: Any?, animator: ValdiAnimator?) {
        getTextViewHelper(view).fontAttributes = value as? FontAttributes
    }

    fun resetFontAttributes(view: T, animator: ValdiAnimator?) {
        getTextViewHelper(view).fontAttributes = null
    }

    fun applyValue(view: T, value: Any?, animator: ValdiAnimator?) {
        getTextViewHelper(view).textValue = value
    }

    fun resetValue(view: T, animator: ValdiAnimator?) {
        getTextViewHelper(view).textValue = null
    }

    fun applyTextGradient(view: T, value: Array<Any>, animator: ValdiAnimator?) {
        getTextViewHelper(view).textGradient = ValdiGradient.fromGradientData(value)
    }

    fun resetTextGradient(view: T, animator: ValdiAnimator?) {
        getTextViewHelper(view).textGradient = null
    }

    fun applyTextShadow(view: T, value: Any?, animator: ValdiAnimator?) {
        if (value !is Array<*>) {
            resetTextShadow(view, animator)
            return
        }

        if (value.size < 5) {
            throw AttributeError("textShadow components should have 5 entries")
        }

        if (!textShadowSupported) {
            resetTextShadow(view, animator)
            return
        }

        var color = ColorConversions.fromRGBA(value[0] as? Long ?: 0)
        var radius = coordinateResolver.toPixel((value[1] as? Double ?: 0.0))
        val opacity = value[2] as? Double ?: 0.0
        val widthOffset = coordinateResolver.toPixel(value[3] as? Double ?: 0.0)
        val heightOffset = coordinateResolver.toPixel(value[4] as? Double ?: 0.0)

        if (radius == 0) {
            if (widthOffset == 0 && heightOffset == 0) {
                resetTextShadow(view, animator)
                return
            }
            radius = 1
        }

        if (opacity < 1) {
            val bitmask = 0x00ffffff
            val shiftedOpacity = (opacity * 255).toInt() shl 24
            val clearedAlpha = color and bitmask
            color = shiftedOpacity or clearedAlpha
        }

        view.bindingTextView.setShadowLayer(radius.toFloat(), widthOffset.toFloat(), heightOffset.toFloat(), color)
    }

    fun resetTextShadow(view: T, animator: ValdiAnimator?) {
        view.bindingTextView.setShadowLayer(0f, 0f, 0f, 0)
    }

    fun applyTextOverflow(view: T, value: String, animator: ValdiAnimator?) {
        view.bindingTextView.ellipsize = when (value) {
            "ellipsis" -> TextUtils.TruncateAt.END
            "clip" -> null
            else -> throw AttributeError("Invalid textOverflow value")
        }
    }

    fun resetTextOverflow(view: T, animator: ValdiAnimator?) {
        view.bindingTextView.ellipsize = TextUtils.TruncateAt.END
    }

    fun applyTextDirection(view: T, value: String, animator: ValdiAnimator?) {
        TextViewUtils.applyTextDirection(view, view.bindingTextView, value)
    }

    fun resetTextDirection(view: T, animator: ValdiAnimator?) {
        TextViewUtils.resetTextDirection(view, view.bindingTextView)
    }

    /**
     * Binds the label `textDirection` attribute. Not part of [bindTextAttributes] because
     * ValdiEditText shares that path and has its own `textDirection` with different values.
     */
    protected fun bindTextDirectionAttribute(attributesBindingContext: AttributesBindingContext<T>) {
        attributesBindingContext.bindStringAttribute("textDirection", true, this::applyTextDirection, this::resetTextDirection)
    }

    /**
     * Binds the text attributes shared by all Valdi text controls. Subclasses call this from their
     * [bindAttributes]; [valueAttributeId] is resolved here so [getTextViewHelper] can supply it.
     */
    protected fun bindTextAttributes(attributesBindingContext: AttributesBindingContext<T>) {
        attributesBindingContext.bindCompositeAttribute("fontAttributes", FONT_ATTRIBUTES_PARTS, this::applyFontAttributes, this::resetFontAttributes)
        attributesBindingContext.registerPreprocessor("customUnderlineStyle", true, this::preprocessCustomUnderlineStyle)
        attributesBindingContext.registerPreprocessor("fontAttributes", true, this::preprocessFontAttributes)

        attributesBindingContext.bindTextAttribute("value", true, this::applyValue, this::resetValue)
        attributesBindingContext.bindUntypedAttribute("textShadow", false, this::applyTextShadow, this::resetTextShadow)
        attributesBindingContext.bindStringAttribute("textOverflow", true, this::applyTextOverflow, this::resetTextOverflow)
        attributesBindingContext.bindArrayAttribute("textGradient", false, this::applyTextGradient, this::resetTextGradient)
        valueAttributeId = attributesBindingContext.getBoundAttributeId("value")
    }
}
