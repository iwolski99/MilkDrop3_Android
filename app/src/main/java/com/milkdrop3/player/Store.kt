package com.milkdrop3.player

import android.content.Context
import android.content.SharedPreferences
import org.json.JSONArray
import org.json.JSONObject

data class Track(val uri: String, val title: String, val artist: String, val durMs: Long)
class PlayList(var name: String, val tracks: MutableList<Track> = mutableListOf())

/** Everything that is remembered between starts. Main thread only. */
object Store {
    lateinit var sp: SharedPreferences
    val lists = mutableListOf<PlayList>()
    var viewList = 0
    var shuffle = false
    var loop = 1                       // 0 off, 1 all, 2 one
    val favs = HashSet<String>()
    val hidden = HashSet<String>()
    var onlyFavs = false
    lateinit var names: Array<String>

    // key, default. Same names and defaults as the PC version.
    val defaults = linkedMapOf(
        "bloom" to .40f, "threshold" to .70f, "brightLimit" to .45f, "chroma" to .35f, "vignette" to .30f, "saturation" to 1.10f, "exposure" to 1f, "grain" to 0f, "beatReact" to 1f,
        "tripMode" to 0f, "tripAmount" to .35f, "tripSpeed" to 1f, "punch" to .50f, "shake" to .25f, "liquid" to .20f, "echo" to .25f, "echoZoom" to .35f, "glitch" to .35f,
        "mirror" to 0f, "mirrorSpin" to .15f, "look" to 0f, "lookAmount" to .8f, "lookOnDrops" to 0f, "rays" to .30f, "raysLength" to .60f, "flare" to .30f, "dof" to .25f,
        "motionBlur" to .20f, "holo" to .15f, "post" to 1f, "sync" to 1f, "syncBars" to 8f, "syncBlend" to 3f, "cutOnDrops" to 1f, "presetSeconds" to 20f, "lock" to 0f, "quality" to 0f, "fps" to 60f,
        // version 2. "v2" is the master switch: at 0 nothing below is used
        "v2" to 1f, "neoMix" to .35f, "neoSpeed" to 1f, "neoReact" to 1f, "neoReflect" to .35f, "neoHue" to 0f, "neoHueSpeed" to .25f, "neoEnabled" to 32767f, "neoQuality" to 0f,
        "mode3d" to 0f, "amount3d" to 1f, "speed3d" to 1f, "relief" to .6f, "vj" to 0f, "evolveAuto" to 0f, "mutation" to .45f)
    val v = HashMap<String, Float>()

    fun load(c: Context) {
        sp = c.getSharedPreferences("md3", Context.MODE_PRIVATE)
        // the app died while version 2 was starting up: come back in version 1, so it can always be opened
        if (sp.getBoolean("guard", false)) { fellBack = sp.getFloat("p.v2", 1f) > .5f; sp.edit().putFloat("p.v2", 0f).putBoolean("guard", false).commit() }
        for ((k, d) in defaults) { v[k] = sp.getFloat("p.$k", d); Native.setParam(k, v[k]!!) }
        Native.setParam("seed", (System.currentTimeMillis() % 100000).toFloat())
        shuffle = sp.getBoolean("shuffle", false); loop = sp.getInt("loop", 1); viewList = sp.getInt("viewList", 0); onlyFavs = sp.getBoolean("onlyFavs", false)
        favs.clear(); favs.addAll(sp.getStringSet("favs", emptySet())!!); hidden.clear(); hidden.addAll(sp.getStringSet("hidden", emptySet())!!)
        lists.clear()
        try {
            val a = JSONArray(sp.getString("lists", "[]"))
            for (i in 0 until a.length()) {
                val o = a.getJSONObject(i); val p = PlayList(o.getString("name")); val t = o.getJSONArray("tracks")
                for (j in 0 until t.length()) { val x = t.getJSONObject(j); p.tracks.add(Track(x.getString("u"), x.getString("t"), x.optString("a"), x.optLong("d"))) }
                lists.add(p)
            }
        } catch (_: Exception) { }
        if (lists.isEmpty()) lists.add(PlayList("My Music"))
        viewList = viewList.coerceIn(0, lists.size - 1)
    }
    fun set(k: String, x: Float) { v[k] = x; Native.setParam(k, x); sp.edit().putFloat("p.$k", x).apply() }
    fun get(k: String) = v[k] ?: 0f
    var fellBack = false
    private var guarded = false
    /** Marks the risky time in which version 2 prepares its graphics. */
    fun guard(on: Boolean) { if (on != guarded) { guarded = on; sp.edit().putBoolean("guard", on).commit() } }
    fun saveLists() {
        val a = JSONArray()
        for (p in lists) { val t = JSONArray(); for (x in p.tracks) t.put(JSONObject().put("u", x.uri).put("t", x.title).put("a", x.artist).put("d", x.durMs)); a.put(JSONObject().put("name", p.name).put("tracks", t)) }
        sp.edit().putString("lists", a.toString()).putInt("viewList", viewList).apply()
    }
    fun saveFlags() { sp.edit().putBoolean("shuffle", shuffle).putInt("loop", loop).putBoolean("onlyFavs", onlyFavs).putInt("viewList", viewList).apply() }
    fun saveMarks() { sp.edit().putStringSet("favs", HashSet(favs)).putStringSet("hidden", HashSet(hidden)).putBoolean("onlyFavs", onlyFavs).apply(); pushMask() }
    fun pushMask() {
        val some = onlyFavs && names.any { it in favs && it !in hidden }
        Native.setMask(ByteArray(names.size) { i -> val n = names[i]; if (n in hidden || (some && n !in favs) || (n in DullPresets.names && n !in favs)) 0 else 1 })
    }
}
