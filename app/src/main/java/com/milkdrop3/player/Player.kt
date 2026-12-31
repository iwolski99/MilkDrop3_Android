package com.milkdrop3.player

import android.content.Context
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTimestamp
import android.media.AudioTrack
import android.media.MediaCodec
import android.media.MediaExtractor
import android.media.MediaFormat
import android.net.Uri
import android.os.Handler
import android.os.Looper
import java.nio.ByteOrder
import java.util.concurrent.LinkedBlockingQueue

/**
 * Decodes your own files and plays them. The picture engine gets the same samples and is told which one is
 * coming out of the speaker right now, so the visuals line up even over Bluetooth. Tracks follow each other without a gap.
 */
class Player(private val ctx: Context) {
    private sealed class Cmd { class Open(val t: Track, val startMs: Long, val play: Boolean) : Cmd(); class Seek(val ms: Long) : Cmd(); class Play(val on: Boolean) : Cmd(); object Stop : Cmd() }
    private class Seg(val start: Long, val offsetMs: Long, val track: Track)

    private val q = LinkedBlockingQueue<Cmd>()
    private val main = Handler(Looper.getMainLooper())
    @Volatile var playing = false; private set
    @Volatile var loaded = false; private set
    @Volatile var volume = 1f; set(x) { field = x; synchronized(lock) { track?.setVolume(x) } }
    /** Asked on the playback thread for the track that should follow; null = stop. */
    var nextTrack: () -> Track? = { null }
    var onTrack: (Track) -> Unit = {}
    var onState: () -> Unit = {}
    var onEnd: () -> Unit = {}
    var onError: (Track, String) -> Unit = { _, _ -> }

    private val lock = Object()
    private var track: AudioTrack? = null
    private var rate = 44100
    private var written = 0L
    private val segs = ArrayList<Seg>()
    private val ts = AudioTimestamp()
    private var lastPos = 0L

    fun open(t: Track, startMs: Long = 0, play: Boolean = true) { q.add(Cmd.Open(t, startMs, play)) }
    fun seek(ms: Long) { q.add(Cmd.Seek(ms)) }
    fun play(on: Boolean) { q.add(Cmd.Play(on)) }
    fun stop() { q.add(Cmd.Stop) }

    /** Index of the sample being heard now, counted since the last start or seek. */
    fun playedFrames(): Long = synchronized(lock) {
        val t = track ?: return 0
        var p = t.playbackHeadPosition.toLong() and 0xffffffffL
        if (playing && t.getTimestamp(ts) && ts.framePosition > 0) {
            val e = ts.framePosition + (System.nanoTime() - ts.nanoTime) * rate / 1_000_000_000L
            if (e in 0..written && p - e < rate * 2) p = e
        }
        p = p.coerceIn(0, written)
        if (playing && p < lastPos && lastPos - p < rate) p = lastPos            // never run backwards because of jitter
        lastPos = p; p
    }
    private fun seg(p: Long): Seg? = synchronized(lock) { segs.lastOrNull { it.start <= p } }
    fun positionMs(): Long { val p = playedFrames(); val s = seg(p) ?: return 0; return s.offsetMs + (p - s.start) * 1000 / rate }

    private val thread = Thread({ loop() }, "md3-player").apply { priority = Thread.MAX_PRIORITY; start() }

    private var ex: MediaExtractor? = null
    private var codec: MediaCodec? = null
    private var cur: Track? = null
    private var inDone = false
    private var outDone = false
    private var ch = 2
    private var floatPcm = false
    private var srcRate = 44100
    private var skipToUs = 0L
    private var pendingSeg: Track? = null
    private var pendingOffset = 0L
    private var buf = FloatArray(0)
    private var announced: Seg? = null

    private fun closeCodec() { try { codec?.stop() } catch (_: Exception) { }; try { codec?.release() } catch (_: Exception) { }; codec = null; try { ex?.release() } catch (_: Exception) { }; ex = null }

    private fun openCodec(t: Track, startMs: Long) {
        closeCodec()
        val e = MediaExtractor(); ex = e
        e.setDataSource(ctx, Uri.parse(t.uri), null)
        var f: MediaFormat? = null
        for (i in 0 until e.trackCount) { val x = e.getTrackFormat(i); if (x.getString(MediaFormat.KEY_MIME)?.startsWith("audio/") == true) { e.selectTrack(i); f = x; break } }
        if (f == null) throw IllegalStateException("no audio in this file")
        if (startMs > 0) e.seekTo(startMs * 1000, MediaExtractor.SEEK_TO_PREVIOUS_SYNC)
        skipToUs = startMs * 1000
        srcRate = f.getInteger(MediaFormat.KEY_SAMPLE_RATE); ch = f.getInteger(MediaFormat.KEY_CHANNEL_COUNT); floatPcm = false
        val c = MediaCodec.createDecoderByType(f.getString(MediaFormat.KEY_MIME)!!); codec = c
        c.configure(f, null, null, 0); c.start()
        inDone = false; outDone = false; cur = t; pendingSeg = t; pendingOffset = startMs
    }

    private fun ensureTrack(r: Int, reset: Boolean) {
        synchronized(lock) {
            val t = track
            if (t != null && rate == r) {
                if (reset) { t.pause(); t.flush(); written = 0; lastPos = 0; segs.clear(); Native.audioStart(r) }
                return
            }
            t?.let { try { it.pause(); it.flush() } catch (_: Exception) { }; it.release() }
            val fmt = AudioFormat.Builder().setSampleRate(r).setEncoding(AudioFormat.ENCODING_PCM_FLOAT).setChannelMask(AudioFormat.CHANNEL_OUT_STEREO).build()
            val min = AudioTrack.getMinBufferSize(r, AudioFormat.CHANNEL_OUT_STEREO, AudioFormat.ENCODING_PCM_FLOAT)
            track = AudioTrack.Builder().setAudioFormat(fmt).setTransferMode(AudioTrack.MODE_STREAM).setBufferSizeInBytes(maxOf(min, r * 8 / 4))
                .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).setAllowedCapturePolicy(AudioAttributes.ALLOW_CAPTURE_BY_ALL).build()).build()
            track!!.setVolume(volume)
            rate = r; written = 0; lastPos = 0; segs.clear(); Native.audioStart(r)
        }
    }

    private fun setPlaying(on: Boolean) {
        if (playing == on) return
        synchronized(lock) { track?.let { if (on) it.play() else it.pause() } }
        playing = on; Native.audioActive(on); main.post { onState() }
    }

    private fun begin(t: Track, ms: Long, play: Boolean) {
        try {
            openCodec(t, ms); ensureTrack(srcRate, true); announced = null; loaded = true
            if (play) { synchronized(lock) { track?.play() }; if (!playing) { playing = true }; Native.audioActive(true) } else setPlaying(false)
            main.post { onTrack(t); onState() }
        } catch (x: Exception) { fail(t, x) }
    }
    private fun fail(t: Track, x: Exception) { closeCodec(); loaded = false; if (playing) setPlaying(false); main.post { onError(t, x.message ?: x.javaClass.simpleName); onState() } }

    private fun loop() {
        while (true) {
            val busy = playing && codec != null
            val c = if (busy) q.poll() else q.take()
            if (c != null) {
                when (c) {
                    is Cmd.Open -> begin(c.t, c.startMs, c.play)
                    is Cmd.Seek -> { var ms = c.ms; while (q.peek() is Cmd.Seek) ms = (q.poll() as Cmd.Seek).ms; cur?.let { begin(seg(playedFrames())?.track ?: it, ms, playing) } }
                    is Cmd.Play -> if (loaded) setPlaying(c.on)
                    is Cmd.Stop -> { setPlaying(false); closeCodec(); loaded = false; cur = null; synchronized(lock) { segs.clear() }; main.post { onState() } }
                }
                continue
            }
            try { step() } catch (x: Exception) { val t = cur; if (t != null) fail(t, x) }
        }
    }

    private fun step() {
        val c = codec ?: return
        announce()
        if (!inDone) {
            val i = c.dequeueInputBuffer(0)
            if (i >= 0) {
                val n = ex!!.readSampleData(c.getInputBuffer(i)!!, 0)
                if (n < 0) { c.queueInputBuffer(i, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM); inDone = true }
                else { c.queueInputBuffer(i, 0, n, ex!!.sampleTime, 0); ex!!.advance() }
            }
        }
        val info = MediaCodec.BufferInfo()
        val o = c.dequeueOutputBuffer(info, 5000)
        if (o == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
            val f = c.outputFormat
            ch = f.getInteger(MediaFormat.KEY_CHANNEL_COUNT); srcRate = f.getInteger(MediaFormat.KEY_SAMPLE_RATE)
            floatPcm = f.containsKey(MediaFormat.KEY_PCM_ENCODING) && f.getInteger(MediaFormat.KEY_PCM_ENCODING) == AudioFormat.ENCODING_PCM_FLOAT
        } else if (o >= 0) {
            if (info.size > 0) {
                val b = c.getOutputBuffer(o)!!; b.position(info.offset); b.limit(info.offset + info.size); b.order(ByteOrder.nativeOrder())
                val n = info.size / (if (floatPcm) 4 else 2) / ch
                if (buf.size < n * 2) buf = FloatArray(n * 2)
                val r = if (ch > 1) 1 else 0
                if (floatPcm) { val s = b.asFloatBuffer(); for (k in 0 until n) { buf[k * 2] = s.get(k * ch); buf[k * 2 + 1] = s.get(k * ch + r) } }
                else { val s = b.asShortBuffer(); for (k in 0 until n) { buf[k * 2] = s.get(k * ch) / 32768f; buf[k * 2 + 1] = s.get(k * ch + r) / 32768f } }
                c.releaseOutputBuffer(o, false)
                // a seek lands on the nearest earlier block: drop what lies before the wanted spot
                var from = 0
                if (skipToUs > 0) { from = ((skipToUs - info.presentationTimeUs) * srcRate / 1_000_000L).coerceIn(0, n.toLong()).toInt(); if (from < n) skipToUs = 0 }
                if (from < n) write(from, n)
            } else c.releaseOutputBuffer(o, false)
            if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) outDone = true
        }
        if (outDone) follow()
    }

    private fun write(from: Int, to: Int) {
        if (srcRate != rate) { drain(); val was = playing; ensureTrack(srcRate, true); if (was) synchronized(lock) { track?.play() } }
        synchronized(lock) { pendingSeg?.let { segs.add(Seg(written, pendingOffset, it)); pendingSeg = null } }
        if (from > 0) System.arraycopy(buf, from * 2, buf, 0, (to - from) * 2)
        val n = to - from; var done = 0
        val t = synchronized(lock) { written += n; track } ?: return
        Native.audioPush(buf, n)
        while (done < n * 2) {
            val w = t.write(buf, done, minOf(n * 2 - done, 4096), AudioTrack.WRITE_NON_BLOCKING)
            if (w < 0) throw IllegalStateException("audio output error $w")
            done += w; announce()
            if (w == 0) {
                Thread.sleep(8)
                val p = q.peek()
                if (p is Cmd.Open || p is Cmd.Seek || p is Cmd.Stop) return                 // this position is about to be thrown away
                if (p is Cmd.Play) { q.poll(); setPlaying(p.on) }
                while (!playing && q.peek().let { it == null || it is Cmd.Play }) { val x = q.poll(); if (x is Cmd.Play) setPlaying(x.on) else Thread.sleep(20) }
            }
        }
    }

    private fun announce() { val s = seg(playedFrames()) ?: return; if (s !== announced) { val first = announced == null; announced = s; if (!first) main.post { onTrack(s.track) } } }

    private fun drain() {
        // let the last samples play out (needed at the very end, and when the sample rate changes)
        val until = System.currentTimeMillis() + 3000
        while (playing && System.currentTimeMillis() < until && q.isEmpty() && playedFrames() < written - rate / 50) { Thread.sleep(10); announce() }
    }

    private fun follow() {
        val old = cur; closeCodec()
        val n = nextTrack()
        if (n == null) { drain(); if (q.isEmpty()) { setPlaying(false); loaded = false; cur = null; main.post { onEnd() } }; return }
        try { openCodec(n, 0) } catch (x: Exception) { cur = old; fail(n, x) }
    }
}
