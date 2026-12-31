package com.milkdrop3.player

import android.annotation.SuppressLint
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.media.AudioAttributes
import android.media.AudioFocusRequest
import android.media.AudioManager
import android.media.MediaMetadata
import android.media.projection.MediaProjection
import android.media.session.MediaSession
import android.media.session.PlaybackState
import android.os.Handler
import android.os.Looper
import java.util.concurrent.FutureTask
import java.util.concurrent.TimeUnit

enum class Source { FILES, APPS, MIC }

/** What is playing or being listened to. Lives as long as the process, so music goes on when the screen is off. Main thread only. */
@SuppressLint("StaticFieldLeak")            // holds the application context only
object Core {
    lateinit var ctx: Context
    lateinit var player: Player
    lateinit var session: MediaSession
    private lateinit var am: AudioManager
    val main = Handler(Looper.getMainLooper())
    var source = Source.FILES; private set
    var listener: Listener? = null; private set
    var projection: MediaProjection? = null
    var now: Track? = null; private set
    var playList = -1
    var playIndex = -1
    private val order = ArrayList<Int>()               // shuffle order
    private var fails = 0
    var changed: () -> Unit = {}
    var say: (String) -> Unit = {}
    private var ready = false
    val t0 = System.nanoTime()

    fun init(c: Context) {
        if (ready) return
        ready = true; ctx = c.applicationContext
        val pack = ctx.assets.open("presets.bin").use { it.readBytes() }
        Native.loadPack(pack); Native.setDataDir(ctx.filesDir.path)
        Store.names = Array(Native.presetCount()) { String(Native.presetName(it), Charsets.UTF_8) }
        Store.load(ctx); Store.pushMask()
        am = ctx.getSystemService(AudioManager::class.java)!!
        player = Player(ctx)
        player.nextTrack = { val f = FutureTask { peekNext(false) }; main.post(f); try { f.get(2, TimeUnit.SECONDS) } catch (_: Exception) { null } }
        player.onTrack = { t -> fails = 0; now = t; locate(t); push() }
        player.onState = { push(); PlayService.update(ctx) }
        player.onEnd = { now = null; push(); PlayService.update(ctx) }
        player.onError = { t, m -> say("Couldn't play ${t.title}: $m"); if (++fails < 6) next(false) else push() }
        session = MediaSession(ctx, "MilkDrop3").apply {
            setCallback(object : MediaSession.Callback() {
                override fun onPlay() { if (!player.playing) toggle() }
                override fun onPause() { if (player.playing) toggle() }
                override fun onSkipToNext() = next(true)
                override fun onSkipToPrevious() = prev()
                override fun onSeekTo(pos: Long) { player.seek(pos); main.postDelayed({ push() }, 300) }
                override fun onStop() { player.play(false) }
            })
        }
        ctx.registerReceiver(object : BroadcastReceiver() { override fun onReceive(c: Context?, i: Intent?) { if (player.playing) player.play(false) } }, IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY))
    }

    // ------------------------------------------------------------ queue
    private fun tracks() = Store.lists.getOrNull(playList)?.tracks
    private fun locate(t: Track) { val l = tracks() ?: return; if (l.getOrNull(playIndex) !== t) { val i = l.indexOfFirst { it === t }; if (i >= 0) playIndex = i } }
    private fun reshuffle(n: Int, first: Int) { order.clear(); order.addAll((0 until n).shuffled()); if (first in 0 until n) { order.remove(first); order.add(0, first) } }
    private fun step(d: Int, user: Boolean): Int {
        val l = tracks() ?: return -1; val n = l.size; if (n == 0) return -1
        if (Store.loop == 2 && !user) return playIndex.coerceIn(0, n - 1)
        if (Store.shuffle) {
            if (order.size != n) reshuffle(n, playIndex)
            val k = order.indexOf(playIndex) + d
            if (k in 0 until n) return order[k]
            if (Store.loop == 0 && !user) return -1
            reshuffle(n, -1); return order[0]
        }
        val i = playIndex + d
        return if (i in 0 until n) i else if (Store.loop == 0 && !user) -1 else (i + n) % n
    }
    private fun peekNext(user: Boolean): Track? { val i = step(1, user); if (i < 0) return null; playIndex = i; return tracks()?.getOrNull(i) }

    fun playAt(list: Int, i: Int) {
        val t = Store.lists.getOrNull(list)?.tracks?.getOrNull(i) ?: return
        if (list != playList) order.clear()
        playList = list; playIndex = i; use(Source.FILES)
        if (!focus()) { say("Another app is holding the sound"); return }
        now = t; player.open(t); push(); PlayService.update(ctx)
    }
    fun toggle() {
        if (source != Source.FILES) return
        if (player.loaded) { if (player.playing) player.play(false) else if (focus()) player.play(true) }
        else if (Store.lists[Store.viewList].tracks.isNotEmpty()) playAt(if (playList >= 0) playList else Store.viewList, if (playIndex >= 0) playIndex else 0)
    }
    fun next(user: Boolean) { val i = step(1, user); if (i >= 0) playAt(playList, i) else player.stop() }
    fun prev() { if (player.positionMs() > 3000) { player.seek(0); return }; val i = step(-1, true); if (i >= 0) playAt(playList, i) }
    fun removed(list: Int, i: Int) { order.clear(); if (list == playList && i < playIndex) playIndex-- }

    // ------------------------------------------------------------ sound source
    fun use(s: Source, proj: MediaProjection? = null) {
        if (s == source && s == Source.FILES) return
        listener?.stop(); listener = null
        if (s != Source.APPS) { projection?.stop(); projection = null }
        if (s != Source.FILES) player.play(false)
        source = s
        try {
            when (s) {
                Source.FILES -> { Native.audioStart(44100); Native.audioActive(false) }
                Source.MIC -> listener = Listener(null)
                Source.APPS -> listener = Listener(proj ?: projection)
            }
        } catch (x: Exception) { say("Can't listen: ${x.message}"); source = Source.FILES; listener = null }
        push(); PlayService.update(ctx)
    }
    /** For the picture: which sample is being heard. -1 = whatever has arrived. */
    fun played(): Long = if (source == Source.FILES) player.playedFrames() else -1

    private var paused = false
    private val focusReq = AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
        .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
        .setOnAudioFocusChangeListener({ c ->
            when (c) {
                AudioManager.AUDIOFOCUS_LOSS -> { paused = false; player.play(false) }
                AudioManager.AUDIOFOCUS_LOSS_TRANSIENT -> { paused = player.playing; player.play(false) }
                AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK -> player.volume = .3f
                AudioManager.AUDIOFOCUS_GAIN -> { player.volume = 1f; if (paused) { paused = false; player.play(true) } }
            }
        }, Handler(Looper.getMainLooper())).build()
    private fun focus() = am.requestAudioFocus(focusReq) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED

    private fun push() {
        val t = now; val p = player.playing && source == Source.FILES
        if (t != null) session.setMetadata(MediaMetadata.Builder().putString(MediaMetadata.METADATA_KEY_TITLE, t.title).putString(MediaMetadata.METADATA_KEY_ARTIST, t.artist).putLong(MediaMetadata.METADATA_KEY_DURATION, t.durMs).build())
        session.setPlaybackState(PlaybackState.Builder().setActions(PlaybackState.ACTION_PLAY or PlaybackState.ACTION_PAUSE or PlaybackState.ACTION_PLAY_PAUSE or PlaybackState.ACTION_SKIP_TO_NEXT or PlaybackState.ACTION_SKIP_TO_PREVIOUS or PlaybackState.ACTION_SEEK_TO)
            .setState(if (p) PlaybackState.STATE_PLAYING else PlaybackState.STATE_PAUSED, if (t != null) player.positionMs() else 0, if (p) 1f else 0f).build())
        session.isActive = t != null && source == Source.FILES
        changed()
    }
}
