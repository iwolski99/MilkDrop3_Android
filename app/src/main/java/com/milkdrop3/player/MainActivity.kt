package com.milkdrop3.player

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.content.pm.PackageManager
import android.content.res.Configuration
import android.database.Cursor
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.media.AudioManager
import android.media.MediaMetadataRetriever
import android.media.projection.MediaProjectionConfig
import android.media.projection.MediaProjectionManager
import android.net.Uri
import android.opengl.GLSurfaceView
import android.os.Build
import android.os.Bundle
import android.provider.DocumentsContract
import android.provider.OpenableColumns
import android.text.Editable
import android.text.InputType
import android.text.TextUtils
import android.text.TextWatcher
import android.view.GestureDetector
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.view.WindowManager
import android.widget.BaseAdapter
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.ImageButton
import android.widget.LinearLayout
import android.widget.ListView
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import java.util.concurrent.Executors
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10
import kotlin.math.abs
import kotlin.math.roundToInt

class MainActivity : Activity() {
    private lateinit var gl: GLSurfaceView
    private lateinit var root: FrameLayout
    private lateinit var ui: FrameLayout           // everything that fades away
    private lateinit var top: LinearLayout
    private lateinit var bar: LinearLayout
    private lateinit var panel: LinearLayout
    private lateinit var body: FrameLayout
    private lateinit var tabRow: LinearLayout
    private lateinit var toast: TextView
    private lateinit var presetName: TextView
    private lateinit var stats: TextView
    private lateinit var title: TextView
    private lateinit var sub: TextView
    private lateinit var seek: SeekBar
    private lateinit var tNow: TextView
    private lateinit var tEnd: TextView
    private lateinit var bPlay: ImageButton
    private lateinit var bShuffle: ImageButton
    private lateinit var bLoop: ImageButton
    private lateinit var bLock: ImageButton
    private lateinit var bHeart: ImageButton
    private lateinit var bHide: ImageButton
    private lateinit var bV2: TextView
    private lateinit var transport: List<View>
    private val st = FloatArray(18)
    private var tab = -1
    private var seeking = false
    private var lastTouch = 0L
    private var shown = true
    private var warnedSilent = false
    private val io = Executors.newSingleThreadExecutor()
    private val d by lazy { resources.displayMetrics.density }
    private fun dp(x: Int) = (x * d).roundToInt()

    private val accent = Color.rgb(156, 140, 255)
    private val dim = Color.argb(170, 235, 235, 255)

    // ================================================================= life cycle
    override fun onCreate(s: Bundle?) {
        super.onCreate(s)
        Core.init(this)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        volumeControlStream = AudioManager.STREAM_MUSIC
        gl = GLSurfaceView(this).apply {
            setEGLContextClientVersion(3); preserveEGLContextOnPause = true
            setRenderer(object : GLSurfaceView.Renderer {
                override fun onSurfaceCreated(g: GL10?, c: EGLConfig?) = Native.contextCreated()
                override fun onSurfaceChanged(g: GL10?, w: Int, h: Int) = Native.resize(w, h)
                override fun onDrawFrame(g: GL10?) = Native.frame((System.nanoTime() - Core.t0) / 1e9 + 1, Core.played())
            })
        }
        root = FrameLayout(this).apply { setBackgroundColor(Color.BLACK); addView(gl, -1, -1) }
        buildUi(); setContentView(root); applyFps(); hideBars()
        root.setOnApplyWindowInsetsListener { _, i -> pad(i); i }
        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), 9)
        if (s == null) shared(intent)
        poke()
    }
    override fun onNewIntent(i: Intent) { super.onNewIntent(i); shared(i) }
    override fun onResume() {
        super.onResume(); Store.guard(Store.get("v2") > .5f); gl.onResume(); hideBars(); v2Since = System.currentTimeMillis()
        if (Store.fellBack) { Store.fellBack = false; root.postDelayed({ say("Version 2 stopped unexpectedly, so this is version 1. Tap V1 to try again.") }, 1500) }
        Core.changed = { refresh() }; Core.say = { say(it) }
        if (micWanted) { micWanted = false; Core.use(Source.MIC) }
        refresh(); root.post(tick)
    }
    private var micWanted = false
    private var v2Since = 0L
    override fun onPause() {
        super.onPause(); gl.onPause(); Store.guard(false); root.removeCallbacks(tick)
        if (Core.source == Source.MIC) { micWanted = true; Core.use(Source.FILES) }      // never listen while nobody is looking
        Core.changed = {}; Core.say = {}
    }
    override fun onWindowFocusChanged(f: Boolean) { super.onWindowFocusChanged(f); if (f) hideBars() }
    override fun onConfigurationChanged(c: Configuration) { super.onConfigurationChanged(c); placePanel() }
    @Deprecated("simple and enough here") override fun onBackPressed() { if (tab >= 0) openTab(-1) else moveTaskToBack(true) }

    @Suppress("DEPRECATION")
    private fun hideBars() {
        if (Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false)
            window.insetsController?.let { it.hide(WindowInsets.Type.systemBars()); it.systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE }
        } else window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or View.SYSTEM_UI_FLAG_FULLSCREEN or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_LAYOUT_STABLE or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
    }
    private fun applyFps() { val f = Store.get("fps"); window.attributes = window.attributes.apply { preferredRefreshRate = f } }

    // ================================================================= building blocks
    private fun glass(r: Int = 22, a: Int = 150) = GradientDrawable(GradientDrawable.Orientation.TL_BR, intArrayOf(Color.argb(a, 34, 30, 62), Color.argb(a + 20, 12, 12, 26))).apply { cornerRadius = dp(r).toFloat(); setStroke(dp(1), Color.argb(70, 255, 255, 255)) }
    private fun label(t: String, size: Float = 14f, c: Int = Color.WHITE, bold: Boolean = false) = TextView(this).apply { text = t; textSize = size; setTextColor(c); if (bold) setTypeface(typeface, android.graphics.Typeface.BOLD) }
    private fun one(t: TextView) = t.apply { maxLines = 1; ellipsize = TextUtils.TruncateAt.END }
    private fun icon(res: Int, desc: String, size: Int = 44, f: () -> Unit) = ImageButton(this).apply {
        setImageResource(res); contentDescription = desc; scaleType = android.widget.ImageView.ScaleType.FIT_CENTER
        val p = dp(size) / 4; setPadding(p, p, p, p)
        val o = android.util.TypedValue(); theme.resolveAttribute(android.R.attr.selectableItemBackgroundBorderless, o, true); setBackgroundResource(o.resourceId)
        setOnClickListener { poke(); f() }; layoutParams = LinearLayout.LayoutParams(dp(size), dp(size))
    }
    private fun row() = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
    private fun chip(t: String, on: Boolean, f: () -> Unit) = label(t, 13f, if (on) Color.WHITE else dim).apply {
        setPadding(dp(14), dp(9), dp(14), dp(9)); gravity = Gravity.CENTER
        background = GradientDrawable().apply { cornerRadius = dp(18).toFloat(); setColor(if (on) Color.argb(190, 112, 92, 230) else Color.argb(40, 255, 255, 255)) }
        setOnClickListener { poke(); f() }
        layoutParams = LinearLayout.LayoutParams(-2, -2).apply { setMargins(0, dp(4), dp(8), dp(4)) }
    }
    private fun ImageButton.tint(on: Boolean) = setColorFilter(if (on) accent else Color.WHITE)

    // ================================================================= the floating interface
    private fun buildUi() {
        ui = FrameLayout(this)
        // ---- top: preset
        presetName = one(label("", 13.5f)); stats = one(label("", 11f, dim))
        bLock = icon(R.drawable.ic_lock_open, "Keep this preset") { Store.set("lock", if (Store.get("lock") > .5f) 0f else 1f); say(if (Store.get("lock") > .5f) "Staying on this preset" else "Presets change with the music"); refresh() }
        bHeart = icon(R.drawable.ic_heart_off, "Favorite") {
            if (st[16] > 0) { Native.breed(if (st[17] > 0) 4 else 2); say(if (st[17] > 0) "Removed from your liked ones" else "Liked. It can be a parent now."); root.postDelayed({ refresh() }, 200) }
            else curPreset()?.let { if (!Store.favs.remove(it)) Store.favs.add(it); Store.saveMarks(); refresh() }
        }
        bHide = icon(R.drawable.ic_block, "Never show this again") { hidePreset() }
        // the way back to version 1: tap the picture, tap this
        bV2 = label("V2", 12.5f, bold = true).apply { gravity = Gravity.CENTER; contentDescription = "Version 2 on or off"; setOnClickListener { poke(); setV2(Store.get("v2") < .5f) }; layoutParams = LinearLayout.LayoutParams(dp(40), dp(28)).apply { setMargins(dp(4), 0, dp(6), 0) } }
        top = row().apply {
            background = glass(); setPadding(dp(16), dp(4), dp(4), dp(4))
            addView(LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; addView(presetName); addView(stats) }, LinearLayout.LayoutParams(0, -2, 1f))
            addView(bV2); addView(bHeart); addView(bHide); addView(bLock)
        }
        ui.addView(top, FrameLayout.LayoutParams(-1, -2, Gravity.TOP))

        // ---- bottom: player
        title = one(label("Add some music", 16f, bold = true)); sub = one(label("", 12.5f, dim))
        tNow = label("0:00", 11f, dim); tEnd = label("0:00", 11f, dim)
        seek = SeekBar(this).apply {
            max = 1000
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onStartTrackingTouch(s: SeekBar) { seeking = true; poke() }
                override fun onProgressChanged(s: SeekBar, p: Int, u: Boolean) { if (u) { poke(); tNow.text = time((Core.now?.durMs ?: 0) * p / 1000) } }
                override fun onStopTrackingTouch(s: SeekBar) { Core.now?.let { Core.player.seek(it.durMs * s.progress / 1000) }; root.postDelayed({ seeking = false }, 350); poke() }
            })
        }
        bShuffle = icon(R.drawable.ic_shuffle, "Shuffle") { Store.shuffle = !Store.shuffle; Store.saveFlags(); refresh() }
        bLoop = icon(R.drawable.ic_repeat, "Repeat") { Store.loop = (Store.loop + 1) % 3; Store.saveFlags(); say(arrayOf("Repeat off", "Repeat the playlist", "Repeat this song")[Store.loop]); refresh() }
        bPlay = icon(R.drawable.ic_play, "Play or pause", 56) { playOrAdd() }
        val seekRow = row().apply { addView(tNow); addView(seek, LinearLayout.LayoutParams(0, dp(32), 1f)); addView(tEnd) }
        val bPrev = icon(R.drawable.ic_prev, "Previous song") { Core.prev() }; val bNext = icon(R.drawable.ic_next, "Next song") { Core.next(true) }
        fun gap() = View(this).apply { layoutParams = LinearLayout.LayoutParams(0, 1, 1f) }
        bar = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; background = glass(26); setPadding(dp(16), dp(12), dp(16), dp(6))
            addView(title); addView(sub); addView(seekRow)
            addView(row().apply {
                addView(icon(R.drawable.ic_list, "Music") { openTab(if (tab == 0) -1 else 0) }); addView(gap()); addView(bShuffle); addView(bPrev); addView(bPlay); addView(bNext); addView(bLoop); addView(gap())
                addView(icon(R.drawable.ic_tune, "Presets, effects and settings") { openTab(if (tab >= 0) -1 else lastTab) })
            }, LinearLayout.LayoutParams(-1, -2))
        }
        transport = listOf(seekRow, bShuffle, bPrev, bPlay, bNext, bLoop)
        ui.addView(bar, FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM))

        // ---- panel with tabs
        tabRow = row(); body = FrameLayout(this)
        panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; background = glass(26, 205); setPadding(dp(14), dp(12), dp(14), dp(4)); visibility = View.GONE; isClickable = true
            addView(tabRow); addView(body, LinearLayout.LayoutParams(-1, 0, 1f))
        }
        ui.addView(panel)
        toast = label("", 14f).apply { background = glass(20, 200); setPadding(dp(18), dp(10), dp(18), dp(10)); alpha = 0f; gravity = Gravity.CENTER }

        val g = GestureDetector(this, object : GestureDetector.SimpleOnGestureListener() {
            override fun onDown(e: MotionEvent) = true
            override fun onSingleTapConfirmed(e: MotionEvent): Boolean { if (tab >= 0) openTab(-1) else if (shown) fade(false) else poke(); return true }
            override fun onDoubleTap(e: MotionEvent): Boolean { if (Core.source == Source.FILES) Core.toggle(); return true }
            override fun onFling(a: MotionEvent?, b: MotionEvent, vx: Float, vy: Float): Boolean {
                val dx = b.x - (a?.x ?: return false); if (abs(dx) < dp(60) || abs(vx) < abs(vy) * 1.3f) return false
                if (dx < 0) Native.next() else Native.prev(); return true
            }
        })
        val pic = View(this).apply { @Suppress("ClickableViewAccessibility") setOnTouchListener { _, e -> g.onTouchEvent(e) } }
        root.addView(pic, -1, -1); root.addView(ui, -1, -1); root.addView(toast, FrameLayout.LayoutParams(-2, -2, Gravity.CENTER))
        placePanel()
    }
    private var insL = 0; private var insT = 0; private var insR = 0; private var insB = 0
    @Suppress("DEPRECATION")
    private fun pad(i: WindowInsets) {
        val c = i.displayCutout; insL = c?.safeInsetLeft ?: 0; insT = c?.safeInsetTop ?: 0; insR = c?.safeInsetRight ?: 0; insB = c?.safeInsetBottom ?: 0
        var ime = 0; if (Build.VERSION.SDK_INT >= 30) ime = i.getInsets(WindowInsets.Type.ime()).bottom
        ui.setPadding(insL + dp(12), insT + dp(10), insR + dp(12), maxOf(insB, ime) + dp(12)); placePanel()
    }
    private fun placePanel() {
        val c = resources.configuration; val land = c.screenWidthDp > c.screenHeightDp; val h = dp(c.screenHeightDp)
        top.layoutParams = FrameLayout.LayoutParams(if (land) dp(minOf(420, c.screenWidthDp / 2 - 20)) else -1, -2, Gravity.TOP or Gravity.START)
        bar.layoutParams = FrameLayout.LayoutParams(if (land) dp(minOf(440, c.screenWidthDp / 2 - 20)) else -1, -2, Gravity.BOTTOM or Gravity.START)
        // sideways: next to the player. upright: above it
        panel.layoutParams = if (land) FrameLayout.LayoutParams(dp(minOf(440, c.screenWidthDp / 2 - 30)), -1, Gravity.END)
        else FrameLayout.LayoutParams(-1, h * 48 / 100, Gravity.BOTTOM).apply { bottomMargin = (if (bar.height > 0) bar.height else dp(168)) + dp(10) }
    }

    // ================================================================= showing and hiding
    private fun poke() { lastTouch = System.currentTimeMillis(); if (!shown) fade(true) }
    private fun fade(on: Boolean) {
        shown = on; ui.animate().cancel()
        if (on) { ui.visibility = View.VISIBLE; refresh() }
        ui.animate().alpha(if (on) 1f else 0f).setDuration(if (on) 160 else 500).withEndAction { if (!shown) ui.visibility = View.GONE }.start()
    }
    private var sayN = 0
    private fun say(t: String) { val n = ++sayN; toast.text = t; toast.animate().alpha(1f).setDuration(150).start(); root.postDelayed({ if (n == sayN) toast.animate().alpha(0f).setDuration(400).start() }, 2600) }
    override fun dispatchTouchEvent(e: MotionEvent): Boolean { if (shown) lastTouch = System.currentTimeMillis(); return super.dispatchTouchEvent(e) }

    private fun setV2(on: Boolean) {
        Store.guard(on); v2Since = System.currentTimeMillis(); Store.set("v2", if (on) 1f else 0f); say(if (on) "Version 2: Neo scenes, 3D and more" else "Version 1: just like before"); refresh(); if (tab >= 0) keepScroll { openTab(tab) }
    }
    private var lastPreset = -999
    private val tick = object : Runnable {
        override fun run() {
            Native.status(st)
            if (st[12] < 1 && System.currentTimeMillis() - v2Since > 12000) Store.guard(false)
            val p = if (st[8] > 0) -st[8].toInt() else st[0].toInt(); if (p != lastPreset) { lastPreset = p; if (shown) refresh() }
            if (shown) {
                put(stats, buildString { if (st[1] > 0) append("${st[1].roundToInt()} BPM  •  "); append("${st[2].roundToInt()} fps  •  ${(if (st[15] > 0) minOf(st[15], st[3], st[4]) else minOf(st[3], st[4])).toInt()}p"); if (st[9] > 0 && st[8] < 1) append("  •  3D"); if (st[10] >= 0) append("  •  ${sections[st[10].toInt().coerceIn(0, 4)]}") })
                val t = Core.now
                if (t != null && !seeking && Core.source == Source.FILES) { val ms = Core.player.positionMs(); put(tNow, time(ms)); put(tEnd, time(t.durMs)); val pr = if (t.durMs > 0) (ms * 1000 / t.durMs).toInt().coerceIn(0, 1000) else 0; if (seek.progress != pr) seek.progress = pr }
                val active = Core.source != Source.FILES || Core.player.playing
                if (active && tab < 0 && !seeking && System.currentTimeMillis() - lastTouch > 3500) fade(false)
            }
            val l = Core.listener
            if (l != null && Core.source == Source.APPS) {
                val quiet = System.currentTimeMillis() - l.silentSince
                if (quiet > 7000 && !warnedSilent && getSystemService(AudioManager::class.java)!!.isMusicActive) { warnedSilent = true; say("That app blocks listening. Try the microphone instead (Music tab).") }
                if (quiet < 1000) warnedSilent = false
            }
            root.postDelayed(this, 250)
        }
    }
    private fun put(v: TextView, t: String) { if (!TextUtils.equals(v.text, t)) v.text = t }          // unchanged text would still cost a layout
    private fun time(ms: Long): String { val s = ms / 1000; return if (s >= 3600) "%d:%02d:%02d".format(s / 3600, s / 60 % 60, s % 60) else "%d:%02d".format(s / 60, s % 60) }
    private fun curPreset(): String? = Store.names.getOrNull(st[0].toInt()) ?: if (st[0] >= Store.names.size) String(Native.presetName(st[0].toInt()), Charsets.UTF_8) else null
    private val sections = arrayOf("calm", "groove", "build", "drop", "breakdown")
    private val scenes = arrayOf("", "Infinity Cathedral", "Quaternion Julia", "Menger Cathedral", "Kleinian Temple", "Hyperbolic Garden", "4D Polytopes", "Liquid Ink", "Strange Attractors", "Living Coral",
        "Hyperspace Palace", "Jeweled Gyroid", "Crystal Lattice", "Chrysanthemum", "Hyperbolic Portals", "Apollonian Mandala")

    private fun refresh() {
        Native.status(st); val scene = st[8].toInt().coerceIn(0, 15); val bred = st[16] > 0; val name = curPreset(); val files = Core.source == Source.FILES
        presetName.text = if (scene > 0) scenes[scene] else name ?: ""
        val loved = if (bred) st[17] > 0 else name in Store.favs
        bHeart.setImageResource(if (loved) R.drawable.ic_heart else R.drawable.ic_heart_off); bHeart.tint(loved); bHeart.visibility = if (scene > 0) View.GONE else View.VISIBLE; bHide.visibility = if (bred) View.GONE else View.VISIBLE
        val v2 = Store.get("v2") > .5f; bV2.text = if (v2) "V2" else "V1"; bV2.setTextColor(if (v2) Color.WHITE else dim)
        bV2.background = GradientDrawable().apply { cornerRadius = dp(14).toFloat(); setColor(if (v2) Color.argb(220, 112, 92, 230) else Color.argb(45, 255, 255, 255)) }
        val lk = Store.get("lock") > .5f; bLock.setImageResource(if (lk) R.drawable.ic_lock else R.drawable.ic_lock_open); bLock.tint(lk)
        for (x in transport) x.visibility = if (files) View.VISIBLE else View.GONE
        val t = Core.now
        when (Core.source) {
            Source.FILES -> { title.text = t?.title ?: if (Store.lists[Store.viewList].tracks.isEmpty()) "Add some music" else "Ready to play"; sub.text = t?.artist?.ifEmpty { Store.lists.getOrNull(Core.playList)?.name ?: "" } ?: "Swipe the picture to change presets" }
            Source.APPS -> { title.text = "Reacting to other apps"; sub.text = "Play something in any app" }
            Source.MIC -> { title.text = "Reacting to the microphone"; sub.text = "Sound around the phone" }
        }
        bPlay.setImageResource(if (Core.player.playing) R.drawable.ic_pause else R.drawable.ic_play)
        bShuffle.tint(Store.shuffle); bLoop.tint(Store.loop > 0); bLoop.setImageResource(if (Store.loop == 2) R.drawable.ic_repeat_one else R.drawable.ic_repeat)
        list?.let { (it.adapter as? BaseAdapter)?.notifyDataSetChanged() }
        root.post { val m = bar.height; if (m > 0 && m != lastBar) { lastBar = m; placePanel() } }
    }
    private var lastBar = 0

    // ================================================================= tabs
    private var lastTab = 1
    private var list: ListView? = null
    private val tabNames = arrayOf("Music", "Presets", "Neo", "Effects", "Settings")
    private fun openTab(i: Int) {
        tab = i; list = null; body.removeAllViews(); tabRow.removeAllViews()
        if (currentFocus is EditText) { getSystemService(android.view.inputmethod.InputMethodManager::class.java)!!.hideSoftInputFromWindow(root.windowToken, 0); currentFocus?.clearFocus() }
        if (i < 0) { panel.visibility = View.GONE; poke(); hideBars(); return }
        lastTab = i; panel.visibility = View.VISIBLE; poke()
        for ((k, n) in tabNames.withIndex()) tabRow.addView(chip(n, k == i) { openTab(k) }.apply { setPadding(0, dp(9), 0, dp(9)); textSize = 12.5f; maxLines = 1; layoutParams = LinearLayout.LayoutParams(0, -2, if (n.length > 6) 1.2f else if (n.length < 4) .8f else 1f).apply { setMargins(dp(2), dp(4), dp(2), dp(4)) } })
        body.addView(when (i) { 0 -> musicTab(); 1 -> presetTab(); 2 -> neoTab(); 3 -> effectsTab(); else -> settingsTab() }, -1, -1)
    }
    private fun col() = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
    private fun wrapRow(items: List<View>) = android.widget.HorizontalScrollView(this).apply { isHorizontalScrollBarEnabled = false; addView(row().apply { for (v in items) addView(v) }) }

    // ---- music
    private fun musicTab(): View = col().apply {
        addView(wrapRow(listOf(chip("My files", Core.source == Source.FILES) { Core.use(Source.FILES); openTab(0) }, chip("Other apps", Core.source == Source.APPS) { listenApps() }, chip("Microphone", Core.source == Source.MIC) { listenMic() })))
        if (Core.source != Source.FILES) {
            addView(label(if (Core.source == Source.APPS) "Play music in any app and the visuals follow it. Some apps don't allow this; if nothing moves, use the microphone." else "The visuals follow the sound around the phone. Nothing is recorded or saved, and it stops when you leave the app.", 13.5f, dim).apply { setPadding(dp(4), dp(10), dp(4), 0) })
            return@apply
        }
        addView(wrapRow(Store.lists.mapIndexed { i, p -> chip(p.name, i == Store.viewList) { Store.viewList = i; Store.saveFlags(); openTab(0) }.apply { setOnLongClickListener { listMenu(i); true } } } + chip("+", false) { ask("New playlist", "") { Store.lists.add(PlayList(it)); Store.viewList = Store.lists.size - 1; Store.saveLists(); openTab(0) } }))
        val tr = Store.lists[Store.viewList].tracks
        addView(row().apply { addView(chip("Add songs", true) { pickFiles() }); addView(chip("Add folder", false) { pickFolder() }); if (tr.isNotEmpty()) addView(label("${tr.size} song${if (tr.size == 1) "" else "s"}", 12f, dim)) })
        addView(ListView(context).apply {
            list = this; divider = null; selector = android.graphics.drawable.ColorDrawable(0)
            adapter = object : BaseAdapter() {
                override fun getCount() = tr.size
                override fun getItem(p: Int) = tr[p]
                override fun getItemId(p: Int) = p.toLong()
                override fun getView(p: Int, c: View?, g: ViewGroup?): View {
                    val r = (c as? LinearLayout) ?: row().apply {
                        setPadding(dp(8), dp(9), dp(4), dp(9))
                        addView(LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; addView(one(label("", 14.5f))); addView(one(label("", 11.5f, dim))) }, LinearLayout.LayoutParams(0, -2, 1f)); addView(label("", 12f, dim))
                    }
                    val t = tr.getOrNull(p) ?: return r; val two = r.getChildAt(0) as LinearLayout; val here = Core.playList == Store.viewList && Core.playIndex == p && Core.now != null
                    (two.getChildAt(0) as TextView).apply { text = t.title; setTextColor(if (here) accent else Color.WHITE) }
                    (two.getChildAt(1) as TextView).apply { text = t.artist; visibility = if (t.artist.isEmpty()) View.GONE else View.VISIBLE }; (r.getChildAt(1) as TextView).text = time(t.durMs)
                    return r
                }
            }
            setOnItemClickListener { _, _, p, _ -> poke(); Core.playAt(Store.viewList, p) }
            setOnItemLongClickListener { _, _, p, _ -> songMenu(p); true }
            if (Core.playList == Store.viewList && Core.playIndex > 3) setSelection(Core.playIndex - 2)
        }, LinearLayout.LayoutParams(-1, 0, 1f))
    }
    private fun songMenu(p: Int) {
        val l = Store.lists[Store.viewList].tracks
        AlertDialog.Builder(this).setTitle(l[p].title).setItems(arrayOf("Move up", "Move down", "Remove from playlist")) { _, w ->
            val moving = Core.playList == Store.viewList; val cur = if (moving) l.getOrNull(Core.playIndex) else null
            when (w) { 0 -> if (p > 0) l.add(p - 1, l.removeAt(p)); 1 -> if (p < l.size - 1) l.add(p + 1, l.removeAt(p)); 2 -> { l.removeAt(p); Core.removed(Store.viewList, p) } }
            if (moving && w < 2 && cur != null) Core.playIndex = l.indexOfFirst { it === cur }
            Store.saveLists(); openTab(0)
        }.show()
    }
    private fun listMenu(i: Int) {
        AlertDialog.Builder(this).setTitle(Store.lists[i].name).setItems(arrayOf("Rename", "Delete playlist")) { _, w ->
            if (w == 0) ask("Rename playlist", Store.lists[i].name) { Store.lists[i].name = it; Store.saveLists(); openTab(0) }
            else AlertDialog.Builder(this).setMessage("Delete the playlist \"${Store.lists[i].name}\"? The music files stay on your phone.").setNegativeButton("Keep", null).setPositiveButton("Delete") { _, _ ->
                if (Core.playList == i) { Core.player.stop(); Core.playList = -1; Core.playIndex = -1 } else if (Core.playList > i) Core.playList--
                Store.lists.removeAt(i); if (Store.lists.isEmpty()) Store.lists.add(PlayList("My Music")); Store.viewList = Store.viewList.coerceAtMost(Store.lists.size - 1); Store.saveLists(); openTab(0)
            }.show()
        }.show()
    }
    private fun ask(t: String, v: String, f: (String) -> Unit) { val e = EditText(this).apply { setText(v); setSingleLine() }; AlertDialog.Builder(this).setTitle(t).setView(FrameLayout(this).apply { setPadding(dp(20), dp(8), dp(20), 0); addView(e) }).setNegativeButton("Cancel", null).setPositiveButton("OK") { _, _ -> val s = e.text.toString().trim(); if (s.isNotEmpty()) f(s) }.show() }

    // ---- presets
    private fun hidePreset() {
        val s = st[8].toInt()
        if (s > 0) { Store.set("neoEnabled", (Store.get("neoEnabled").toInt() and (1 shl (s - 1)).inv()).toFloat()); Native.next(); say("Hidden. Tick it again in the Neo tab."); refresh(); if (tab == 2) keepScroll { openTab(2) }; return }
        val n = curPreset() ?: return; Store.hidden.add(n); Store.favs.remove(n); Store.saveMarks(); Native.next(); say("Hidden. You can bring it back in Presets."); refresh() }
    private var filter = 0
    private var query = ""
    private fun presetTab(): View = col().apply {
        val idx = ArrayList<Int>()
        val sorted = Store.names.indices.sortedBy { Store.names[it].lowercase().trimStart('_', '(', ' ', '-', '$') }
        fun fill() { idx.clear(); for (i in sorted) { val n = Store.names[i]; if ((filter == 0 || (filter == 1 && n in Store.favs) || (filter == 2 && n in Store.hidden)) && (query.isEmpty() || n.contains(query, true))) idx.add(i) } }
        fill()
        addView(EditText(context).apply {
            hint = "Search ${Store.names.size} presets"; setText(query); setSingleLine(); inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS; textSize = 14f; setTextColor(Color.WHITE); setHintTextColor(dim)
            addTextChangedListener(object : TextWatcher { override fun afterTextChanged(e: Editable?) { query = e.toString().trim(); fill(); (list?.adapter as? BaseAdapter)?.notifyDataSetChanged() }; override fun beforeTextChanged(a: CharSequence?, b: Int, c: Int, x: Int) {}; override fun onTextChanged(a: CharSequence?, b: Int, c: Int, x: Int) {} })
        })
        addView(wrapRow(listOf(chip("All", filter == 0) { filter = 0; openTab(1) }, chip("Favorites", filter == 1) { filter = 1; openTab(1) }, chip("Hidden", filter == 2) { filter = 2; openTab(1) }, chip("Random", false) { Native.next() },
            chip("Only play favorites", Store.onlyFavs) { Store.onlyFavs = !Store.onlyFavs; Store.saveMarks(); if (Store.onlyFavs && Store.favs.isEmpty()) say("Tap the heart on presets you like first"); openTab(1) })))
        addView(ListView(context).apply {
            list = this; divider = null; selector = android.graphics.drawable.ColorDrawable(0); isFastScrollEnabled = true
            adapter = object : BaseAdapter() {
                override fun getCount() = idx.size
                override fun getItem(p: Int) = idx[p]
                override fun getItemId(p: Int) = p.toLong()
                override fun getView(p: Int, c: View?, g: ViewGroup?): View = ((c as? TextView) ?: one(label("", 14f)).apply { setPadding(dp(8), dp(11), dp(24), dp(11)) }).apply { val i = idx[p]; val n = Store.names[i]; text = if (n in Store.favs) "♥  $n" else n; setTextColor(if (i == st[0].toInt()) accent else if (n in Store.hidden) dim else Color.WHITE) }
            }
            setOnItemClickListener { _, _, p, _ -> poke(); if (filter == 2) { Store.hidden.remove(Store.names[idx[p]]); Store.saveMarks(); say("It's back in the mix"); openTab(1) } else { Native.show(idx[p]); st[0] = idx[p].toFloat(); st[8] = 0f; (adapter as BaseAdapter).notifyDataSetChanged() } }
            val here = idx.indexOf(st[0].toInt()); if (here > 3) setSelection(here - 2)
        }, LinearLayout.LayoutParams(-1, 0, 1f))
    }

    // ---- version 2
    private fun neoTab(): View = ScrollView(this).apply { addView(col().apply {
        val on = Store.get("v2") > .5f
        addView(row().apply {
            background = glass(18, 120); setPadding(dp(14), dp(10), dp(10), dp(10))
            addView(col().apply { addView(label("Version 2", 15.5f, bold = true)); addView(label(if (on) "Neo scenes, 3D, Auto VJ and breeding are on" else "Off: the app runs exactly like version 1", 12f, dim)) }, LinearLayout.LayoutParams(0, -2, 1f))
            addView(android.widget.Switch(context).apply { isChecked = on; contentDescription = "Version 2"; setOnCheckedChangeListener { _, b -> setV2(b) } })
        })
        if (!on) return@apply
        if (st[12] > 0) addView(label("Still preparing ${st[12].toInt()} scenes. They join in as they get ready.", 12f, dim).apply { setPadding(dp(4), dp(8), 0, 0) })
        addView(head("3D mode for every preset")); addView(choice0("mode3d", "Off", "Tunnel", "Planet", "Mirror room", "Fractal hall", "Landscape", "Auto") ); if (Store.get("mode3d") > .5f) { addView(slider("3D amount", "amount3d", 0f, 1f)); addView(slider("Speed", "speed3d", 0f, 2.5f)); addView(slider("Relief", "relief", 0f, 1f)) }
        addView(head("Auto VJ")); addView(switch("Follow the song", "vj")); addView(label("Works out calm parts, builds and drops, and picks scenes, 3D and effect strength to match.", 12f, dim).apply { setPadding(dp(4), 0, dp(4), 0) })
        addView(head("Breed presets"))
        val bred = st[16] > 0
        addView(wrapRow(listOf(chip("Breed", true) { Native.breed(1); again() }, chip("Like", false) { if (st[8] > 0) say("Like is for presets, not Neo scenes") else { Native.breed(2); say("Liked. More like that."); again() } }, chip("Skip", false) { Native.breed(3); say("Skipped. Here's another."); again() })))
        addView(label(if (bred) "On now: ${curPreset() ?: ""}" else "Breed mixes the preset on screen with another one into something new. Like and Skip teach it your taste.", 12f, dim).apply { setPadding(dp(4), 0, dp(4), 0) })
        if (st[13] > 0) addView(label("${st[13].toInt()} votes so far, ${st[14].toInt()} saved", 12f, dim).apply { setPadding(dp(4), dp(2), 0, 0) })
        addView(switch("Always breed: every change is new", "evolveAuto")); addView(slider("Mutation", "mutation", 0f, 1f))
        addView(head("Neo scenes")); addView(label("Tap to show one now. Ticked ones also come up by themselves.", 12f, dim).apply { setPadding(dp(4), 0, 0, dp(4)) })
        for (i in 1..15) addView(row().apply {
            setPadding(dp(4), dp(1), 0, dp(1)); val now = st[8].toInt() == i; val lv = Native.sceneLevel(i)
            addView(label(scenes[i], 14f, if (now) accent else Color.WHITE).apply { setPadding(0, dp(9), 0, dp(9)); setOnClickListener { poke(); Native.show(-i); again() } }, LinearLayout.LayoutParams(0, -2, 1f))
            if (lv == 4) addView(label("too heavy", 11f, Color.rgb(255, 170, 120))) else if (lv >= 2) addView(label("eased", 11f, dim))
            addView(android.widget.CheckBox(context).apply { contentDescription = scenes[i]; isChecked = Store.get("neoEnabled").toInt() shr (i - 1) and 1 == 1; setOnCheckedChangeListener { _, b -> poke(); val m = Store.get("neoEnabled").toInt(); Store.set("neoEnabled", (if (b) m or (1 shl (i - 1)) else m and (1 shl (i - 1)).inv()).toFloat()) } })
        })
        addView(chip("Back to presets", false) { Native.show(-100); again() })
        addView(slider("How often", "neoMix", 0f, 1f)); addView(slider("Speed", "neoSpeed", 0f, 2.5f)); addView(slider("Music reaction", "neoReact", 0f, 2f)); addView(slider("Reflections", "neoReflect", 0f, 1f)); addView(slider("Palette", "neoHue", 0f, 1f)); addView(slider("Palette drift", "neoHueSpeed", 0f, 1f))
        addView(head("Scene sharpness")); addView(choice("neoQuality", listOf("Auto", "540p", "720p"), listOf(0f, 540f, 720f)))
        addView(label("Auto keeps the frame rate up: a scene that slows your phone gets easier to draw, and one that is still too heavy stops coming up by itself.", 12f, dim).apply { setPadding(dp(4), 0, dp(4), dp(6)) })
        addView(chip("Measure all scenes again", false) { Native.resetSpeed(); say("Starting fresh"); again() })
        addView(View(context), LinearLayout.LayoutParams(1, dp(16)))
    }) }
    private fun again() { root.postDelayed({ Native.status(st); refresh(); if (tab == 2) keepScroll { openTab(2) } }, 450) }

    // ---- effects and settings
    private fun head(t: String) = label(t.uppercase(), 11.5f, accent, true).apply { letterSpacing = .12f; setPadding(dp(4), dp(16), 0, dp(6)) }
    private fun slider(t: String, k: String, lo: Float, hi: Float) = row().apply {
        val num = label("%.2f".format(Store.get(k)), 12f, dim).apply { gravity = Gravity.END }
        addView(label(t, 13.5f), LinearLayout.LayoutParams(dp(112), -2)); addView(SeekBar(context).apply {
            max = 200; progress = ((Store.get(k) - lo) / (hi - lo) * 200).roundToInt()
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener { override fun onProgressChanged(s: SeekBar, p: Int, u: Boolean) { if (u) { poke(); val x = lo + (hi - lo) * p / 200f; Store.set(k, x); num.text = "%.2f".format(x) } }; override fun onStartTrackingTouch(s: SeekBar) {}; override fun onStopTrackingTouch(s: SeekBar) {} })
        }, LinearLayout.LayoutParams(0, dp(38), 1f)); addView(num, LinearLayout.LayoutParams(dp(36), -2))
    }
    private fun choice(k: String, names: List<String>, vals: List<Float>, after: () -> Unit = {}): View = wrapRow(names.mapIndexed { i, n -> chip(n, abs(Store.get(k) - vals[i]) < .01f) { Store.set(k, vals[i]); after(); keepScroll { openTab(tab) } } })
    private fun choice0(k: String, vararg names: String) = choice(k, names.toList(), names.indices.map { it.toFloat() })
    private fun switch(t: String, k: String) = row().apply { addView(label(t, 13.5f), LinearLayout.LayoutParams(0, -2, 1f)); addView(android.widget.Switch(context).apply { isChecked = Store.get(k) > .5f; setOnCheckedChangeListener { _, b -> poke(); Store.set(k, if (b) 1f else 0f); refresh() } }); setPadding(dp(4), dp(4), dp(4), dp(4)) }
    private fun keepScroll(f: () -> Unit) { val y = (body.getChildAt(0) as? ScrollView)?.scrollY ?: 0; f(); (body.getChildAt(0) as? ScrollView)?.let { s -> s.post { s.scrollTo(0, y) } } }
    private fun reset(m: Map<String, Float>) { for ((k, x) in m) Store.set(k, x); keepScroll { openTab(tab) } }
    private val fxKeys = Store.defaults.keys.takeWhile { it != "sync" }

    private fun effectsTab(): View = ScrollView(this).apply { addView(col().apply {
        addView(wrapRow(listOf(
            chip("Trippy", false) { reset(fxKeys.associateWith { Store.defaults[it]!! } + mapOf("tripMode" to 4f, "mirror" to 6f, "lookOnDrops" to 1f)) },
            chip("Default", false) { reset(fxKeys.associateWith { Store.defaults[it]!! }) },
            chip("Classic MilkDrop", false) { reset(fxKeys.associateWith { Store.defaults[it]!! } + listOf("bloom", "chroma", "vignette", "grain", "tripMode", "punch", "shake", "liquid", "echo", "glitch", "mirror", "look", "lookOnDrops", "rays", "flare", "dof", "motionBlur", "holo").associateWith { 0f } + mapOf("saturation" to 1f, "brightLimit" to 1f)) })))
        addView(head("Kaleidoscope")); addView(choice0("mirror", "Off", "Mirror", "Quad", "6-way", "8-way", "12-way", "Auto")); addView(slider("Spin", "mirrorSpin", 0f, 1f))
        addView(head("Color")); addView(choice0("look", "None", "Synthwave", "Acid", "Ice", "Inferno", "Noir", "Vintage", "Neon")); addView(switch("New look on every drop", "lookOnDrops")); addView(slider("Look strength", "lookAmount", 0f, 1f)); addView(slider("Saturation", "saturation", 0f, 2f)); addView(slider("Exposure", "exposure", .5f, 2f))
        addView(head("Light")); addView(slider("Brightness limit", "brightLimit", .15f, 1f)); addView(slider("Bloom", "bloom", 0f, 2f)); addView(slider("Bloom from", "threshold", 0f, 1.5f)); addView(slider("God rays", "rays", 0f, 1f)); addView(slider("Ray length", "raysLength", 0f, 1f)); addView(slider("Lens flare", "flare", 0f, 1f)); addView(slider("Holographic", "holo", 0f, 1f))
        addView(head("Motion")); addView(slider("Beat reaction", "beatReact", 0f, 2f)); addView(slider("Kick punch", "punch", 0f, 2f)); addView(slider("Shake", "shake", 0f, 2f)); addView(slider("Liquid", "liquid", 0f, 2f)); addView(slider("Glitch", "glitch", 0f, 2f)); addView(slider("Echo trails", "echo", 0f, 1f)); addView(slider("Trail zoom", "echoZoom", 0f, 1f)); addView(slider("Motion blur", "motionBlur", 0f, 1f))
        addView(head("Trip layer")); addView(choice0("tripMode", "Off", "Tunnel", "Fractal", "Kaleido", "Auto")); addView(slider("Amount", "tripAmount", 0f, 1f)); addView(slider("Speed", "tripSpeed", 0f, 3f))
        addView(head("Lens")); addView(slider("Color fringe", "chroma", 0f, 2f)); addView(slider("Soft edges", "dof", 0f, 1f)); addView(slider("Vignette", "vignette", 0f, 1f)); addView(slider("Grain", "grain", 0f, 1f))
        addView(View(context), LinearLayout.LayoutParams(1, dp(16)))
    }) }
    private fun settingsTab(): View = ScrollView(this).apply { addView(col().apply {
        addView(head("Version")); addView(wrapRow(listOf(chip("Version 1", Store.get("v2") < .5f) { setV2(false) }, chip("Version 2", Store.get("v2") > .5f) { setV2(true) })))
        addView(head("Preset changes")); addView(switch("Change with the music", "sync")); addView(label("Change every", 13f, dim)); addView(choice("syncBars", listOf("4 bars", "8 bars", "16 bars", "32 bars"), listOf(4f, 8f, 16f, 32f))); addView(switch("Hard cut on drops", "cutOnDrops"))
        addView(label("Blend over", 13f, dim)); addView(choice0("syncBlend", "Cut", "1 beat", "2 beats", "4 beats", "8 beats")); addView(slider("Without a beat (s)", "presetSeconds", 5f, 120f))
        addView(head("Picture quality")); addView(choice("quality", listOf("Auto", "540p", "720p", "1080p"), listOf(0f, 540f, 720f, 1080f))); addView(label("Auto aims for 720p and eases down to 540p if your phone needs it.", 12f, dim))
        addView(head("Frame rate")); addView(choice("fps", listOf("60", "90", "120"), listOf(60f, 90f, 120f)) { applyFps() }); addView(label("Higher is smoother but warmer and uses more battery.", 12f, dim))
        addView(head("Controls")); addView(label("Swipe left or right: next or previous preset\nTap: show or hide the controls\nDouble tap: play or pause\nHold a song or playlist: more options", 13f, dim).apply { setLineSpacing(dp(4).toFloat(), 1f) })
        addView(head("About")); addView(label("MilkDrop presets by their authors. Preset engine: projectM 4 (LGPL 2.1). Effects from MilkDrop 3 Player.\nVersion ${try { packageManager.getPackageInfo(packageName, 0).versionName } catch (_: Exception) { "" }}", 12f, dim))
        val e = String(Native.error()); if (e.isNotBlank()) addView(label("Graphics message: $e", 12f, Color.rgb(255, 170, 120)).apply { setTextIsSelectable(true) })
        addView(View(context), LinearLayout.LayoutParams(1, dp(16)))
    }) }

    // ================================================================= sound sources
    private fun playOrAdd() { if (!Core.player.loaded && Store.lists[Store.viewList].tracks.isEmpty()) pickFiles() else Core.toggle() }
    private fun needMic(code: Int): Boolean { if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) return false; requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), code); return true }
    private fun listenMic() { if (needMic(1)) return; Core.use(Source.MIC); openTab(0) }
    private fun listenApps() {
        if (needMic(2)) return
        val m = getSystemService(MediaProjectionManager::class.java)!!
        @Suppress("DEPRECATION") startActivityForResult(if (Build.VERSION.SDK_INT >= 34) m.createScreenCaptureIntent(MediaProjectionConfig.createConfigForDefaultDisplay()) else m.createScreenCaptureIntent(), 3)
    }
    override fun onRequestPermissionsResult(code: Int, p: Array<out String>, r: IntArray) {
        if (code == 9) return
        if (r.firstOrNull() != PackageManager.PERMISSION_GRANTED) { say("Listening needs the microphone permission"); return }
        if (code == 1) listenMic() else if (code == 2) listenApps()
    }

    // ================================================================= adding music
    @Suppress("DEPRECATION")
    private fun pickFiles() = startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("audio/*").putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true).addFlags(Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION), 1)
    @Suppress("DEPRECATION") private fun pickFolder() = startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).addFlags(Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION), 2)

    @Deprecated("simple and enough here")
    override fun onActivityResult(code: Int, res: Int, data: Intent?) {
        if (code == 3) {
            if (res != RESULT_OK || data == null) { say("Android needs that OK to share the sound"); return }
            micWanted = false
            startForegroundService(Intent(this, PlayService::class.java).setAction("capture").putExtra("code", res).putExtra("data", data)); root.postDelayed({ if (tab == 0) openTab(0) }, 700); return
        }
        if (res != RESULT_OK || data == null) return
        val uris = ArrayList<Uri>(); val clip = data.clipData
        if (clip != null) for (i in 0 until clip.itemCount) uris.add(clip.getItemAt(i).uri) else data.data?.let { uris.add(it) }
        if (code == 1) { for (u in uris) keep(u); add(uris, Store.viewList) }
        if (code == 2) { val tree = data.data ?: return; keep(tree); say("Looking for music..."); val into = Store.viewList; io.execute { val f = ArrayList<Uri>(); try { walk(tree, DocumentsContract.getTreeDocumentId(tree), f, 0) } catch (_: Exception) { }; runOnUiThread { if (f.isEmpty()) say("No music found in that folder") else add(f, into) } } }
    }
    private fun keep(u: Uri) { try { contentResolver.takePersistableUriPermission(u, Intent.FLAG_GRANT_READ_URI_PERMISSION) } catch (_: Exception) { } }
    private fun walk(tree: Uri, id: String, out: ArrayList<Uri>, depth: Int) {
        if (depth > 8 || out.size > 5000) return
        val dirs = ArrayList<String>(); val files = ArrayList<Pair<String, Uri>>()
        contentResolver.query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), arrayOf(DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_DISPLAY_NAME), null, null, null)?.use { c: Cursor ->
            while (c.moveToNext()) { val m = c.getString(1) ?: ""; val n = c.getString(2) ?: ""; if (m == DocumentsContract.Document.MIME_TYPE_DIR) dirs.add(c.getString(0)) else if (m.startsWith("audio/") && !n.contains(".m3u", true) || n.lowercase().endsWith(".flac")) files.add(n.lowercase() to DocumentsContract.buildDocumentUriUsingTree(tree, c.getString(0))) }
        }
        files.sortBy { it.first }; for (f in files) out.add(f.second); for (x in dirs.sorted()) walk(tree, x, out, depth + 1)
    }
    private fun add(uris: List<Uri>, into: Int, playNow: Boolean = false) {
        val to = Store.lists.getOrNull(into) ?: return
        say("Adding ${uris.size} song${if (uris.size == 1) "" else "s"}...")
        io.execute {
            val got = uris.map { read(it) }
            runOnUiThread {
                val at = to.tracks.size; to.tracks.addAll(got); Store.saveLists(); val li = Store.lists.indexOf(to)
                if (playNow || (!Core.player.loaded && Core.source == Source.FILES)) Core.playAt(li, at)
                say("Added ${got.size} song${if (got.size == 1) "" else "s"}"); if (tab == 0) openTab(0); refresh()
            }
        }
    }
    private fun read(u: Uri): Track {
        var t = ""; var a = ""; var ms = 0L; val m = MediaMetadataRetriever()
        try { m.setDataSource(this, u); t = m.extractMetadata(MediaMetadataRetriever.METADATA_KEY_TITLE) ?: ""; a = m.extractMetadata(MediaMetadataRetriever.METADATA_KEY_ARTIST) ?: ""; ms = m.extractMetadata(MediaMetadataRetriever.METADATA_KEY_DURATION)?.toLongOrNull() ?: 0 } catch (_: Exception) { }
        try { m.release() } catch (_: Exception) { }
        if (t.isBlank()) try { contentResolver.query(u, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { if (it.moveToFirst()) t = (it.getString(0) ?: "").substringBeforeLast('.') } } catch (_: Exception) { }
        return Track(u.toString(), t.ifBlank { "Unknown song" }, a, ms)
    }
    @Suppress("DEPRECATION")
    private fun shared(i: Intent?) { val u = when (i?.action) { Intent.ACTION_VIEW -> i.data; Intent.ACTION_SEND -> i.getParcelableExtra(Intent.EXTRA_STREAM); else -> null } ?: return; keep(u); add(listOf(u), Store.viewList, true) }
}
