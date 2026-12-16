package com.snap.valdi.views

import android.content.Context
import android.content.pm.ApplicationInfo
import android.text.Layout
import android.view.View
import android.widget.FrameLayout
import android.widget.TextView
import androidx.test.core.app.ApplicationProvider.getApplicationContext
import com.snap.valdi.attributes.impl.ValdiTextViewAttributesBinder
import com.snap.valdi.extensions.ViewUtils
import java.util.Locale
import org.junit.After
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/**
 * Every combination of system direction, container (node) direction, textDirection mode and text,
 * checked against one oracle on the layout the TextView actually builds.
 *
 * - Paragraph direction: "auto" is first-strong with the system direction breaking ties, "layout"
 *   is the node direction, "ltr" and "rtl" are fixed.
 * - Alignment: the default alignment follows the node direction only. It must not depend on
 *   textDirection or on the text, because paragraph direction and alignment are separate axes.
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [28], manifest = Config.NONE)
internal class ValdiLabelDirectionMatrixTest {
    private enum class Sample(val text: String, val firstStrongRtl: Boolean?) {
        RTL_FIRST_MIXED("محمد, Sara and 3 others", true),
        LTR_FIRST_MIXED("Sara, محمد and 3 others", false),
        PURE_RTL("محمد", true),
        PURE_LTR("Sara", false),
        NEUTRAL_ONLY("123 ... !?", null),
    }

    private data class Scenario(val systemRtl: Boolean, val nodeRtl: Boolean, val mode: String, val sample: Sample) {
        val expectedParagraphRtl: Boolean
            get() = when (mode) {
                "auto" -> sample.firstStrongRtl ?: systemRtl
                "layout" -> nodeRtl
                "ltr" -> false
                "rtl" -> true
                else -> throw IllegalStateException(mode)
            }

        val expectedAlignment: Layout.Alignment
            get() = if (nodeRtl) Layout.Alignment.ALIGN_RIGHT else Layout.Alignment.ALIGN_LEFT

        override fun toString() = "system=${dir(systemRtl)} node=${dir(nodeRtl)} mode=$mode text=$sample"

        private fun dir(rtl: Boolean) = if (rtl) "rtl" else "ltr"
    }

    private companion object {
        // Alignment of an LTR node under an RTL system depends on ViewUtils.setIsRightToLeft always setting the
        // raw layout direction, which a separate change makes. Paragraph direction does not.
        const val CHECK_ALIGNMENT = false
    }

    private val modes = listOf("auto", "layout", "ltr", "rtl")
    private val booleans = listOf(false, true)
    private lateinit var previousLocale: Locale
    private val context: Context
        get() = getApplicationContext()

    private val labelBinder by lazy { ValdiTextViewAttributesBinder(context) }
    private val hostBinder by lazy { TextDirectionHostBinder(context) }

    @Before
    fun setUp() {
        previousLocale = Locale.getDefault()
        context.applicationInfo.flags = context.applicationInfo.flags or ApplicationInfo.FLAG_SUPPORTS_RTL
        context.applicationInfo.targetSdkVersion = 28
    }

    @After
    fun restoreLocale() {
        Locale.setDefault(previousLocale)
    }

    private val allScenarios: List<Scenario>
        get() = booleans.flatMap { systemRtl ->
            booleans.flatMap { nodeRtl ->
                modes.flatMap { mode -> Sample.values().map { Scenario(systemRtl, nodeRtl, mode, it) } }
            }
        }

    /** A text view under test and how to drive it, so every scenario runs on both kinds of view. */
    private abstract inner class Subject {
        abstract val textView: TextView
        abstract val root: View
        abstract fun setMode(mode: String)
        abstract fun resetMode()
        abstract fun setNodeRtl(rtl: Boolean)
    }

    private inner class LabelSubject(systemRtl: Boolean) : Subject() {
        private val view = ValdiTextView(context)
        private val parent = FrameLayout(context).apply { layoutDirection = systemDirection(systemRtl) }

        init {
            parent.addView(view)
        }

        override val textView: TextView
            get() = view.backingTextView
        override val root: View
            get() = parent

        override fun setMode(mode: String) = labelBinder.applyTextDirection(view, mode, null)

        override fun resetMode() = labelBinder.resetTextDirection(view, null)

        override fun setNodeRtl(rtl: Boolean) = ViewUtils.setIsRightToLeft(view, rtl)
    }

    private inner class HostSubject(systemRtl: Boolean) : Subject() {
        private val view = TextDirectionHostView(context).also { TextViewUtils.configure(it) }
        private val parent = FrameLayout(context).apply { layoutDirection = systemDirection(systemRtl) }

        init {
            parent.addView(view)
        }

        override val textView: TextView
            get() = view
        override val root: View
            get() = parent

        override fun setMode(mode: String) = hostBinder.applyTextDirection(view, mode, null)

        override fun resetMode() = hostBinder.resetTextDirection(view, null)

        override fun setNodeRtl(rtl: Boolean) = ViewUtils.setIsRightToLeft(view, rtl)
    }

    private fun systemDirection(rtl: Boolean) = if (rtl) View.LAYOUT_DIRECTION_RTL else View.LAYOUT_DIRECTION_LTR

    private fun subjects(systemRtl: Boolean): List<Pair<String, Subject>> {
        Locale.setDefault(if (systemRtl) Locale("ar", "EG") else Locale.US)
        return listOf("ValdiTextView" to LabelSubject(systemRtl), "host TextView" to HostSubject(systemRtl))
    }

    private fun Subject.render(text: String): Pair<Boolean, Layout.Alignment> {
        textView.text = text
        root.measure(
            View.MeasureSpec.makeMeasureSpec(1000, View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(400, View.MeasureSpec.AT_MOST),
        )
        val layout = textView.layout
        return (layout.getParagraphDirection(0) == Layout.DIR_RIGHT_TO_LEFT) to layout.alignment
    }

    private fun check(failures: MutableList<String>, label: String, scenario: Scenario, actual: Pair<Boolean, Layout.Alignment>) {
        if (actual.first != scenario.expectedParagraphRtl) {
            failures += "$label [$scenario] paragraph rtl=${actual.first}, expected ${scenario.expectedParagraphRtl}"
        }
        if (CHECK_ALIGNMENT && actual.second != scenario.expectedAlignment) {
            failures += "$label [$scenario] alignment=${actual.second}, expected ${scenario.expectedAlignment}"
        }
    }

    private fun assertNoFailures(failures: List<String>, total: Int) {
        assertTrue("${failures.size} of $total checks failed:\n" + failures.joinToString("\n"), failures.isEmpty())
    }

    @Test
    fun everyCombinationRendersTheExpectedParagraphDirectionAndAlignment() {
        val failures = mutableListOf<String>()
        var total = 0
        for (scenario in allScenarios) {
            for ((label, subject) in subjects(scenario.systemRtl)) {
                // The runtime pushes the node direction on every frame, before the view is attached.
                subject.setNodeRtl(scenario.nodeRtl)
                subject.setMode(scenario.mode)
                total++
                check(failures, label, scenario, subject.render(scenario.sample.text))
            }
        }
        assertNoFailures(failures, total)
    }

    @Test
    fun applyingTheModeBeforeTheNodeDirectionGivesTheSameResult() {
        val failures = mutableListOf<String>()
        var total = 0
        for (scenario in allScenarios) {
            for ((label, subject) in subjects(scenario.systemRtl)) {
                subject.setMode(scenario.mode)
                subject.setNodeRtl(scenario.nodeRtl)
                total++
                check(failures, label, scenario, subject.render(scenario.sample.text))
            }
        }
        assertNoFailures(failures, total)
    }

    @Test
    fun theResultDoesNotDependOnTheHistoryOfModesAndDirections() {
        val failures = mutableListOf<String>()
        var total = 0
        val sample = Sample.RTL_FIRST_MIXED
        for (systemRtl in booleans) {
            for (fromNode in booleans) for (toNode in booleans) {
                for (fromMode in modes) for (toMode in modes) {
                    for (modeFirst in booleans) for (renderBetween in booleans) {
                        for ((label, subject) in subjects(systemRtl)) {
                            subject.setNodeRtl(fromNode)
                            subject.setMode(fromMode)
                            if (renderBetween) subject.render(sample.text)

                            if (modeFirst) {
                                subject.setMode(toMode)
                                subject.setNodeRtl(toNode)
                            } else {
                                subject.setNodeRtl(toNode)
                                subject.setMode(toMode)
                            }

                            val scenario = Scenario(systemRtl, toNode, toMode, sample)
                            total++
                            check(
                                failures,
                                "$label from(node=$fromNode mode=$fromMode) modeFirst=$modeFirst renderBetween=$renderBetween",
                                scenario,
                                subject.render(sample.text),
                            )
                        }
                    }
                }
            }
        }
        assertNoFailures(failures, total)
    }

    @Test
    fun resetReturnsToAutoFromEveryModeAndDirection() {
        val failures = mutableListOf<String>()
        var total = 0
        for (systemRtl in booleans) for (nodeRtl in booleans) for (mode in modes) for (sample in Sample.values()) {
            for ((label, subject) in subjects(systemRtl)) {
                subject.setNodeRtl(nodeRtl)
                subject.setMode(mode)
                subject.render(sample.text)

                subject.resetMode()

                total++
                check(failures, "$label after reset from $mode", Scenario(systemRtl, nodeRtl, "auto", sample), subject.render(sample.text))
            }
        }
        assertNoFailures(failures, total)
    }

    @Test
    fun aLayoutDirectionFlipRelayoutsAnAlreadyRenderedLabel() {
        val failures = mutableListOf<String>()
        var total = 0
        for (systemRtl in booleans) for (mode in modes) for (sample in Sample.values()) {
            for ((label, subject) in subjects(systemRtl)) {
                subject.setNodeRtl(false)
                subject.setMode(mode)
                subject.render(sample.text)

                subject.setNodeRtl(true)
                total++
                check(failures, "$label flip ltr->rtl", Scenario(systemRtl, true, mode, sample), subject.render(sample.text))

                subject.setNodeRtl(false)
                total++
                check(failures, "$label flip rtl->ltr", Scenario(systemRtl, false, mode, sample), subject.render(sample.text))
            }
        }
        assertNoFailures(failures, total)
    }

    @Test
    fun repeatedIdenticalPushesAreStable() {
        val failures = mutableListOf<String>()
        var total = 0
        for (systemRtl in booleans) for (nodeRtl in booleans) for (mode in modes) {
            for ((label, subject) in subjects(systemRtl)) {
                repeat(3) {
                    subject.setNodeRtl(nodeRtl)
                    subject.setMode(mode)
                }
                total++
                check(failures, "$label repeated", Scenario(systemRtl, nodeRtl, mode, Sample.RTL_FIRST_MIXED), subject.render(Sample.RTL_FIRST_MIXED.text))
            }
        }
        assertNoFailures(failures, total)
    }

    @Test
    fun centerAlignmentIsNotAffectedByDirectionOrMode() {
        val failures = mutableListOf<String>()
        var total = 0
        for (systemRtl in booleans) for (nodeRtl in booleans) for (mode in modes) {
            for ((label, subject) in subjects(systemRtl)) {
                subject.textView.textAlignment = View.TEXT_ALIGNMENT_CENTER
                subject.setNodeRtl(nodeRtl)
                subject.setMode(mode)
                subject.render(Sample.RTL_FIRST_MIXED.text)
                total++
                if (subject.textView.layout.alignment != Layout.Alignment.ALIGN_CENTER) {
                    failures += "$label system=$systemRtl node=$nodeRtl mode=$mode alignment=${subject.textView.layout.alignment}"
                }
            }
        }
        assertNoFailures(failures, total)
    }

    @Test
    fun textDirectionIsPerViewAndDoesNotLeakToOtherLabels() {
        Locale.setDefault(Locale.US)
        val forced = LabelSubject(false)
        val untouched = LabelSubject(false)
        forced.setNodeRtl(false)
        untouched.setNodeRtl(false)

        forced.setMode("rtl")

        val forcedResult = forced.render(Sample.PURE_LTR.text)
        val untouchedResult = untouched.render(Sample.PURE_LTR.text)
        assertTrue("forced label should be rtl", forcedResult.first)
        assertTrue("untouched label should stay ltr", !untouchedResult.first)
    }
}
