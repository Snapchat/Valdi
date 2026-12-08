package com.snap.valdi.views

import android.view.View
import androidx.test.core.app.ApplicationProvider.getApplicationContext
import com.snap.valdi.utils.ReplacementAwareTextDirectionHeuristic
import java.util.Locale
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [28], manifest = Config.NONE)
internal class ValdiTextDirectionFixFlagTest {
    private val replacement = '\uFFFC'
    private val caption = "Thank you so much"
    private val animatedBuffer = CharArray(caption.length) { replacement }
    private lateinit var previousLocale: Locale

    @Before
    fun useArabicLocale() {
        previousLocale = Locale.getDefault()
        Locale.setDefault(Locale("ar", "EG"))
    }

    @After
    fun restoreLocale() {
        Locale.setDefault(previousLocale)
    }

    private fun label(fixEnabled: Boolean?) =
        ValdiLabelBackingTextView(getApplicationContext()).apply {
            // Production labels run with the locale direction (TextViewUtils). TextView reads the resolved
            // direction, which an unattached view only resolves once a layout direction is set explicitly.
            textDirection = View.TEXT_DIRECTION_LOCALE
            layoutDirection = View.LAYOUT_DIRECTION_LOCALE
            firstStrongTextDirectionOverride = fixEnabled
            text = caption
        }

    @Test
    fun labelFlagOffReturnsTheUnwrappedHeuristic() {
        assertFalse(label(false).textDirectionHeuristic is ReplacementAwareTextDirectionHeuristic)
    }

    @Test
    fun labelFlagOnWrapsTheFlagOffHeuristic() {
        val view = label(false)
        val base = view.textDirectionHeuristic

        view.firstStrongTextDirectionOverride = true
        val heuristic = view.textDirectionHeuristic

        assertTrue(heuristic is ReplacementAwareTextDirectionHeuristic)
        assertSame(base, (heuristic as ReplacementAwareTextDirectionHeuristic).delegate)
    }

    @Test
    fun labelFlagOnLeavesReplacementCharsWithoutAnimatedSpansAlone() {
        // The text holds no animated span, so other replacement spans (images, mentions) keep the old result.
        val view = label(false)
        val flagOff = view.textDirectionHeuristic.isRtl(animatedBuffer, 0, animatedBuffer.size)

        view.firstStrongTextDirectionOverride = true

        assertEquals(flagOff, view.textDirectionHeuristic.isRtl(animatedBuffer, 0, animatedBuffer.size))
    }

    @Test
    fun labelFlagOnKeepsPlainTextResolution() {
        val plain = caption.toCharArray()

        assertFalse(label(true).textDirectionHeuristic.isRtl(plain, 0, plain.size))
        assertFalse(label(false).textDirectionHeuristic.isRtl(plain, 0, plain.size))
    }

    @Test
    fun labelWithoutRuntimeDefaultsToFlagOff() {
        assertFalse(label(null).textDirectionHeuristic is ReplacementAwareTextDirectionHeuristic)
    }

    @Test
    fun labelFlagOnCachesTheWrapper() {
        val view = label(true)

        assertSame(view.textDirectionHeuristic, view.textDirectionHeuristic)
    }

    @Test
    fun labelFlagCanBeTurnedOffAfterBeingOn() {
        val view = label(false)
        val base = view.textDirectionHeuristic
        view.firstStrongTextDirectionOverride = true
        assertTrue(view.textDirectionHeuristic is ReplacementAwareTextDirectionHeuristic)

        view.firstStrongTextDirectionOverride = false

        assertSame(base, view.textDirectionHeuristic)
    }
}
