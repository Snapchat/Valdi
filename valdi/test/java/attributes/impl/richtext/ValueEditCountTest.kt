package com.snap.valdi.attributes.impl.richtext

import android.content.Context
import android.graphics.Typeface
import android.view.View
import android.widget.TextView
import androidx.test.core.app.ApplicationProvider.getApplicationContext
import com.snap.valdi.attributes.impl.fonts.FontManager
import com.snap.valdi.attributes.impl.fonts.TypefaceResLoader
import com.snap.valdi.logger.Logger
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/**
 * Covers the `valueEditCount` guard that keeps a lagging JS render from overwriting newer typing.
 *
 * The hold itself only engages on ValdiEditTextInput, which this target can't construct (no AppCompat
 * resources, see ValdiEditTextMultilineTest), so the decision is tested directly and the helper is
 * checked to leave non-editable text views alone.
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [28], manifest = Config.NONE)
internal class ValueEditCountTest {

    private object NoopLogger : Logger {
        override fun log(level: Int, message: String?) = Unit
        override fun log(level: Int, err: Throwable?, message: String?) = Unit
    }

    @Test
    fun valueIsHeldOnlyWhileBehindTheUsersEdits() {
        assertFalse("no count means the guard is off", TextViewHelper.isValueBehindUserEdits(null, 5))
        assertFalse("a value that accounts for every edit applies", TextViewHelper.isValueBehindUserEdits(5, 5))
        assertTrue("a value computed before the latest edit is held", TextViewHelper.isValueBehindUserEdits(4, 5))
        assertFalse(
            "a count from a previous view instance must not block updates",
            TextViewHelper.isValueBehindUserEdits(12, 0),
        )
    }

    @Test
    fun nonEditableTextViewIgnoresValueEditCount() {
        val view = TextView(getApplicationContext())
        val fontManager = FontManager(getApplicationContext(), object : TypefaceResLoader {
            override fun loadTypeface(context: Context, resId: Int): Typeface = Typeface.DEFAULT
        })
        val helper = TextViewHelper(view, fontManager, FontAttributes.default, 0, NoopLogger)

        helper.valueEditCount = 0
        helper.textValue = "Typ"
        helper.onMeasure(
            View.MeasureSpec.makeMeasureSpec(400, View.MeasureSpec.AT_MOST),
            View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED),
        )

        assertEquals("Typ", view.text.toString())
    }
}
