package app.organicmaps.routing

import android.content.res.Configuration
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.TextView
import androidx.appcompat.content.res.AppCompatResources
import androidx.appcompat.view.ContextThemeWrapper
import androidx.appcompat.widget.AppCompatImageView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import app.organicmaps.R
import app.organicmaps.sdk.car.RoutingUtils
import app.organicmaps.sdk.routing.CarDirection
import app.organicmaps.sdk.routing.LaneInfo
import app.organicmaps.sdk.routing.LaneWay
import app.organicmaps.sdk.widgets.lanes.LanesDrawable
import app.organicmaps.sdk.widgets.lanes.LanesView
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/** Draws the navigation header with lanes, and the lanes image for Android Auto. */
@RunWith(AndroidJUnit4::class)
class LanesScreenshotTest {
    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private val tileColor = Color.rgb(0xFF, 0xD6, 0x0A)
    private val preferred = arrayOf(
        lane(LaneWay.Left, LaneWay.Left),
        lane(LaneWay.Left, LaneWay.Left, isPreferred = true),
        lane(LaneWay.None, LaneWay.Through),
        lane(LaneWay.None, LaneWay.Through, LaneWay.Right),
    )
    private val exit = Array(6) {
        if (it < 4) lane(LaneWay.None, LaneWay.Through) else lane(LaneWay.SlightRight, LaneWay.SlightRight)
    }

    @Test
    fun phoneHeader() {
        val left = CarDirection.TurnLeft
        for (isNight in listOf(false, true)) {
            val name = if (isNight) "phone-preferred-dark" else "phone-preferred-light"
            val image = header(name, isNight, "East College Parkway", left, CarDirection.TurnSlightRight, preferred)
            assertTrue(hasTile(image))
        }
        header("phone-no-street-name", false, "", left, null, preferred)
        val longName = "A street with a very long name which takes two lines in the header of the map"
        val image = header("phone-six-lanes", false, longName, CarDirection.ExitHighwayToRight, null, exit)
        assertFalse(hasTile(image))
    }

    @Test
    fun androidAutoImage() {
        val twelve = Array(12) { if (it < 10) lane(LaneWay.None, LaneWay.Through) else exit[5] }
        val images = mapOf("auto-preferred" to preferred, "auto-six-lanes" to exit, "auto-twelve-lanes" to twelve)
        for ((name, lanes) in images) {
            onMain {
                val method = RoutingUtils::class.java.getDeclaredMethod("createLanesBitmap", LanesDrawable::class.java)
                method.isAccessible = true
                val lanesImage = method.invoke(null, LanesDrawable(themedContext(true), lanes)) as Bitmap
                assertTrue(lanesImage.width <= 6 * lanesImage.height)
                val image = Bitmap.createBitmap(lanesImage.width + 40, lanesImage.height + 40, Bitmap.Config.ARGB_8888)
                val canvas = Canvas(image)
                canvas.drawColor(Color.rgb(0x1E, 0x4D, 0x2B))
                canvas.drawBitmap(lanesImage, 20f, 20f, null)
                save(name, image)
            }
        }
    }

    @Test
    fun lanesDoNotTintOtherIcons() = onMain {
        val context = themedContext(false)
        val expected = drawIcon(context)
        LanesDrawable(context, preferred)
        assertTrue(expected.sameAs(drawIcon(context)))
    }

    private fun drawIcon(context: ContextThemeWrapper): Bitmap {
        val icon = AppCompatResources.getDrawable(context, LaneWay.Left.mTurnRes)!!
        val image = Bitmap.createBitmap(icon.intrinsicWidth, icon.intrinsicHeight, Bitmap.Config.ARGB_8888)
        icon.setBounds(0, 0, image.width, image.height)
        icon.draw(Canvas(image))
        return image
    }

    private fun header(
        name: String,
        isNight: Boolean,
        street: String,
        turn: CarDirection,
        nextTurn: CarDirection?,
        lanes: Array<LaneInfo>,
    ): Bitmap {
        lateinit var image: Bitmap
        onMain {
            val context = themedContext(isNight)
            val density = context.resources.displayMetrics.density
            val parent = FrameLayout(context)
            parent.setBackgroundColor(if (isNight) Color.DKGRAY else Color.rgb(0xEC, 0xEA, 0xE4))
            // As in activities, plain image views ignore app:tint.
            val inflater = LayoutInflater.from(context).cloneInContext(context)
            inflater.setFactory { name, viewContext, attrs ->
                if (name == "ImageView") AppCompatImageView(viewContext, attrs) else null
            }
            val top = inflater.inflate(R.layout.layout_nav_top, parent, false) as ViewGroup
            parent.addView(top)
            // The same steps as in NavigationController.
            val turnFrame = top.findViewById<View>(R.id.nav_next_turn_frame)
            turnFrame.findViewById<ImageView>(R.id.turn).setImageResource(turn.getTurnRes(0))
            turnFrame.findViewById<TextView>(R.id.distance).text = "300 m"
            val nextFrame = top.findViewById<View>(R.id.nav_next_next_turn_frame)
            nextFrame.visibility = if (nextTurn == null) View.GONE else View.VISIBLE
            nextTurn?.let { nextFrame.findViewById<ImageView>(R.id.turn).setImageResource(it.turnRes) }
            top.findViewById<TextView>(R.id.street).text = street
            val streetFrame = top.findViewById<View>(R.id.street_frame)
            streetFrame.visibility = if (street.isEmpty()) View.INVISIBLE else View.VISIBLE
            top.findViewById<View>(R.id.nav_speed_limit).visibility = View.GONE
            val lanesView = top.findViewById<LanesView>(R.id.lanes)
            lanesView.setLanes(lanes)
            assertEquals(View.VISIBLE, lanesView.visibility)
            val width = (411 * density).toInt()
            val height = (300 * density).toInt()
            parent.measure(
                View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY),
                View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY),
            )
            parent.layout(0, 0, width, height)
            image = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
            parent.draw(Canvas(image))
            save(name, image)
        }
        return image
    }

    private fun themedContext(isNight: Boolean): ContextThemeWrapper {
        val config = Configuration(instrumentation.targetContext.resources.configuration)
        val night = if (isNight) Configuration.UI_MODE_NIGHT_YES else Configuration.UI_MODE_NIGHT_NO
        config.uiMode = (config.uiMode and Configuration.UI_MODE_NIGHT_MASK.inv()) or night
        return ContextThemeWrapper(instrumentation.targetContext.createConfigurationContext(config), R.style.MwmTheme)
    }

    private fun lane(active: LaneWay, vararg ways: LaneWay, isPreferred: Boolean = false) =
        LaneInfo(arrayOf(*ways), active, isPreferred)

    private fun hasTile(image: Bitmap): Boolean {
        val pixels = IntArray(image.width * image.height)
        image.getPixels(pixels, 0, image.width, 0, 0, image.width, image.height)
        return pixels.count { it == tileColor } > 100
    }

    private fun save(name: String, image: Bitmap) {
        val dir = File(instrumentation.targetContext.filesDir, "screenshots")
        assertTrue(dir.isDirectory || dir.mkdirs())
        File(dir, "$name.png").outputStream().use { assertTrue(image.compress(Bitmap.CompressFormat.PNG, 100, it)) }
    }

    private fun onMain(block: () -> Unit) {
        var error: Throwable? = null
        instrumentation.runOnMainSync {
            try {
                block()
            } catch (t: Throwable) {
                error = t
            }
        }
        error?.let { throw it }
    }
}
