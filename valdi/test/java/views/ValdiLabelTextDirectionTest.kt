package com.snap.valdi.views

import android.content.Context
import android.content.pm.ApplicationInfo
import android.text.Layout
import android.view.View
import android.widget.FrameLayout
import androidx.test.core.app.ApplicationProvider.getApplicationContext
import com.snap.valdi.attributes.impl.ValdiTextViewAttributesBinder
import com.snap.valdi.exceptions.AttributeError
import com.snap.valdi.extensions.ViewUtils
import com.snap.valdi.utils.ReplacementAwareTextDirectionHeuristic
import java.util.Locale
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [28], manifest = Config.NONE)
internal class ValdiLabelTextDirectionTest {
    private val arabicName = "محمد"

    // Localized English copy that embeds an Arabic name first: the reported bug.
    private val rtlFirstInEnglishCopy = "$arabicName, Sara and 3 others"

    // Localized Arabic copy that embeds a Latin name first.
    private val ltrFirstInArabicCopy = "Sara و$arabicName و٣ آخرين"
    private val neutralOnly = "123 ... !?"

    private lateinit var previousLocale: Locale
    private val context: Context
        get() = getApplicationContext()

    private val labelBinder by lazy { ValdiTextViewAttributesBinder(context) }
    private val hostBinder by lazy { TextDirectionHostBinder(context) }

    @Before
    fun setUp() {
        previousLocale = Locale.getDefault()
        Locale.setDefault(Locale.US)
        // With manifest = NONE the app declares neither supportsRtl nor a target SDK. View then ignores
        // explicit text directions, and below API 17 getLayoutDirection() always reports LTR.
        context.applicationInfo.flags = context.applicationInfo.flags or ApplicationInfo.FLAG_SUPPORTS_RTL
        context.applicationInfo.targetSdkVersion = 28
    }

    @After
    fun restoreLocale() {
        Locale.setDefault(previousLocale)
    }

    private fun label(): ValdiTextView = ValdiTextView(context)

    private fun host(): TextDirectionHostView = TextDirectionHostView(context).also { TextViewUtils.configure(it) }

    private fun ValdiTextView.isRtl(text: String): Boolean = backing.isRtl(text)

    private val ValdiTextView.backing: ValdiLabelBackingTextView
        get() = backingTextView as ValdiLabelBackingTextView

    private fun ValdiLabelBackingTextView.isRtl(text: String): Boolean {
        val chars = text.toCharArray()
        return textDirectionHeuristic.isRtl(chars, 0, chars.size)
    }

    private fun TextDirectionHostView.isRtl(text: String): Boolean {
        val chars = text.toCharArray()
        return textDirectionHeuristic.isRtl(chars, 0, chars.size)
    }

    // ValdiTextView

    @Test
    fun labelAutoFollowsFirstStrongCharacter() {
        val view = label()

        labelBinder.applyTextDirection(view, "auto", null)

        assertTrue(view.isRtl(rtlFirstInEnglishCopy))
        assertFalse(view.isRtl("Sara, $arabicName and 3 others"))
    }

    @Test
    fun labelLtrForcesLtrForRtlFirstText() {
        val view = label()

        labelBinder.applyTextDirection(view, "ltr", null)

        assertFalse(view.isRtl(rtlFirstInEnglishCopy))
        assertFalse(view.isRtl(arabicName))
    }

    @Test
    fun labelRtlForcesRtlForLtrFirstText() {
        val view = label()

        labelBinder.applyTextDirection(view, "rtl", null)

        assertTrue(view.isRtl("Sara, $arabicName"))
        assertTrue(view.isRtl("Sara"))
    }

    @Test
    fun labelLayoutUsesLtrParagraphInLtrLayoutRegardlessOfFirstWord() {
        val view = label()
        ViewUtils.setIsRightToLeft(view, false)

        labelBinder.applyTextDirection(view, "layout", null)

        assertFalse(view.isRtl(rtlFirstInEnglishCopy))
        assertFalse(view.isRtl("Sara, $arabicName and 3 others"))
        assertFalse(view.isRtl(arabicName))
    }

    @Test
    fun labelLayoutUsesRtlParagraphInRtlLayoutRegardlessOfFirstWord() {
        val view = label()
        ViewUtils.setIsRightToLeft(view, true)

        labelBinder.applyTextDirection(view, "layout", null)

        assertTrue(view.isRtl(ltrFirstInArabicCopy))
        assertTrue(view.isRtl("Sara"))
        assertTrue(view.isRtl(arabicName))
    }

    @Test
    fun labelLayoutResolvesTextWithoutStrongCharactersFromLayoutDirection() {
        val ltr = label().also { ViewUtils.setIsRightToLeft(it, false) }
        val rtl = label().also { ViewUtils.setIsRightToLeft(it, true) }
        labelBinder.applyTextDirection(ltr, "layout", null)
        labelBinder.applyTextDirection(rtl, "layout", null)

        assertFalse(ltr.isRtl(neutralOnly))
        assertTrue(rtl.isRtl(neutralOnly))
    }

    @Test
    fun labelLayoutIgnoresTheDeviceLocale() {
        Locale.setDefault(Locale("ar", "EG"))
        val view = label()
        ViewUtils.setIsRightToLeft(view, false)

        labelBinder.applyTextDirection(view, "layout", null)

        assertFalse(view.isRtl(rtlFirstInEnglishCopy))
    }

    @Test
    fun labelLayoutFollowsALaterLayoutDirectionChange() {
        val view = label()
        ViewUtils.setIsRightToLeft(view, false)
        labelBinder.applyTextDirection(view, "layout", null)
        assertFalse(view.isRtl("Sara"))

        ViewUtils.setIsRightToLeft(view, true)
        assertTrue(view.isRtl("Sara"))

        ViewUtils.setIsRightToLeft(view, false)
        assertFalse(view.isRtl("Sara"))
    }

    @Test
    fun labelLayoutFollowsTheNodeDirectionEvenWhenAndroidRtlAlignmentIsOff() {
        val previous = ViewUtils.enableTextAlignmentForRTL
        ViewUtils.enableTextAlignmentForRTL = false
        try {
            val view = label()
            labelBinder.applyTextDirection(view, "layout", null)

            ViewUtils.setIsRightToLeft(view, true)

            assertTrue(view.isRtl("Sara"))
        } finally {
            ViewUtils.enableTextAlignmentForRTL = previous
        }
    }

    @Test
    fun labelDirectionChangesDoNotAffectLabelsThatAreNotInLayoutMode() {
        val view = label()
        labelBinder.applyTextDirection(view, "ltr", null)

        ViewUtils.setIsRightToLeft(view, true)

        assertFalse(view.isRtl(arabicName))
    }

    @Test
    fun labelSwitchingFromLayoutToExplicitDirectionStopsFollowingLayout() {
        val view = label()
        ViewUtils.setIsRightToLeft(view, false)
        labelBinder.applyTextDirection(view, "layout", null)

        labelBinder.applyTextDirection(view, "rtl", null)
        ViewUtils.setIsRightToLeft(view, false)

        assertTrue(view.isRtl("Sara"))
    }

    @Test
    fun labelSwitchingFromExplicitDirectionToLayoutFollowsLayout() {
        val view = label()
        ViewUtils.setIsRightToLeft(view, false)
        labelBinder.applyTextDirection(view, "rtl", null)

        labelBinder.applyTextDirection(view, "layout", null)

        assertFalse(view.isRtl("Sara"))
    }

    @Test
    fun labelResetRestoresAutoFromEveryMode() {
        for (mode in listOf("ltr", "rtl", "layout")) {
            val view = label()
            ViewUtils.setIsRightToLeft(view, false)
            labelBinder.applyTextDirection(view, mode, null)

            labelBinder.resetTextDirection(view, null)
            ViewUtils.setIsRightToLeft(view, true)

            assertTrue("auto after reset from $mode", view.isRtl(rtlFirstInEnglishCopy))
            assertFalse("first strong after reset from $mode", view.isRtl("Sara"))
        }
    }

    @Test
    fun labelRejectsUnknownValuesWithoutChangingTheCurrentMode() {
        val view = label()
        ViewUtils.setIsRightToLeft(view, false)
        labelBinder.applyTextDirection(view, "layout", null)

        val error = runCatching { labelBinder.applyTextDirection(view, "sideways", null) }.exceptionOrNull()
        ViewUtils.setIsRightToLeft(view, true)

        assertTrue(error is AttributeError)
        assertTrue(view.isRtl("Sara"))
    }

    @Test
    fun labelLayoutUsesTheReplacementAwareWrapperWhenTheFlagIsOn() {
        val view = label()
        ViewUtils.setIsRightToLeft(view, false)
        labelBinder.applyTextDirection(view, "layout", null)
        view.backing.firstStrongTextDirectionOverride = true
        view.backing.text = rtlFirstInEnglishCopy

        assertTrue(view.backing.textDirectionHeuristic is ReplacementAwareTextDirectionHeuristic)
        assertFalse(view.isRtl(rtlFirstInEnglishCopy))
    }

    @Test
    fun paragraphDirectionOfTheBuiltLayoutFollowsLayoutMode() {
        val view = label()
        ViewUtils.setIsRightToLeft(view, false)
        view.backing.text = rtlFirstInEnglishCopy
        val widthSpec = View.MeasureSpec.makeMeasureSpec(1000, View.MeasureSpec.AT_MOST)
        val heightSpec = View.MeasureSpec.makeMeasureSpec(1000, View.MeasureSpec.AT_MOST)
        view.backing.measure(widthSpec, heightSpec)
        assertEquals(Layout.DIR_RIGHT_TO_LEFT, view.backing.layout.getParagraphDirection(0))

        labelBinder.applyTextDirection(view, "layout", null)
        view.backing.measure(widthSpec, heightSpec)

        assertEquals(Layout.DIR_LEFT_TO_RIGHT, view.backing.layout.getParagraphDirection(0))
    }

    // Alignment follows the node direction, including an LTR node inside an RTL system.

    private fun measuredAlignment(view: ValdiTextView, parentDirection: Int): Layout.Alignment {
        val parent = FrameLayout(context)
        parent.layoutDirection = parentDirection
        view.backing.text = "Sara and 3 others"
        parent.addView(view)
        // Measure from the root so layout direction resolves down the hierarchy, as in a real layout pass.
        parent.measure(
            View.MeasureSpec.makeMeasureSpec(1000, View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(200, View.MeasureSpec.AT_MOST),
        )
        return view.backing.layout.alignment
    }

    @Test
    fun ltrNodeAlignsLeftWhenItIsAttachedUnderAnRtlSystem() {
        val view = label()
        // The runtime pushes the node direction on every frame, before the view is attached.
        ViewUtils.setIsRightToLeft(view, false)

        assertEquals(Layout.Alignment.ALIGN_LEFT, measuredAlignment(view, View.LAYOUT_DIRECTION_RTL))
    }

    @Test
    fun rtlNodeAlignsRightWhenItIsAttachedUnderAnLtrSystem() {
        val view = label()
        ViewUtils.setIsRightToLeft(view, true)

        assertEquals(Layout.Alignment.ALIGN_RIGHT, measuredAlignment(view, View.LAYOUT_DIRECTION_LTR))
    }

    @Test
    fun nodeDirectionStillWinsWhenAnLtrNodeIsPushedAgain() {
        val view = label()
        ViewUtils.setIsRightToLeft(view, false)
        ViewUtils.setIsRightToLeft(view, false)

        assertEquals(Layout.Alignment.ALIGN_LEFT, measuredAlignment(view, View.LAYOUT_DIRECTION_RTL))
    }

    // Host-app text views (ComposerSnapTextView, ComposerEmojiTextView) share the same path.

    @Test
    fun hostViewLtrAndRtlForceTheDirection() {
        val view = host()

        hostBinder.applyTextDirection(view, "ltr", null)
        assertFalse(view.isRtl(rtlFirstInEnglishCopy))

        hostBinder.applyTextDirection(view, "rtl", null)
        assertTrue(view.isRtl("Sara"))
    }

    @Test
    fun hostViewLayoutFollowsTheNodeDirection() {
        val view = host()
        ViewUtils.setIsRightToLeft(view, false)
        hostBinder.applyTextDirection(view, "layout", null)
        assertFalse(view.isRtl(rtlFirstInEnglishCopy))

        ViewUtils.setIsRightToLeft(view, true)

        assertTrue(view.isRtl("Sara"))
        assertTrue(view.isRtl(ltrFirstInArabicCopy))
    }

    @Test
    fun hostViewResetRestoresFirstStrong() {
        val view = host()
        hostBinder.applyTextDirection(view, "ltr", null)

        hostBinder.resetTextDirection(view, null)

        assertTrue(view.isRtl(rtlFirstInEnglishCopy))
    }

    @Test
    fun hostViewRejectsUnknownValues() {
        val error = runCatching { hostBinder.applyTextDirection(host(), "sideways", null) }.exceptionOrNull()

        assertTrue(error is AttributeError)
    }
}
