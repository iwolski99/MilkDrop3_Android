package com.milkdrop3.player

import android.annotation.SuppressLint
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioPlaybackCaptureConfiguration
import android.media.AudioRecord
import android.media.MediaRecorder
import android.media.projection.MediaProjection
import kotlin.math.abs
import kotlin.math.max
import kotlin.math.min

/** Feeds the picture from other apps' sound or from the microphone. */
@SuppressLint("MissingPermission")          // asked for in MainActivity before this is used
class Listener(proj: MediaProjection?) {
    private val rate = 48000
    @Volatile private var on = true
    @Volatile var level = 0f; private set
    @Volatile var silentSince = System.currentTimeMillis(); private set
    private val rec: AudioRecord
    private val mic = proj == null

    init {
        val f = AudioFormat.Builder().setSampleRate(rate).setEncoding(AudioFormat.ENCODING_PCM_FLOAT).setChannelMask(if (mic) AudioFormat.CHANNEL_IN_MONO else AudioFormat.CHANNEL_IN_STEREO).build()
        val b = AudioRecord.Builder().setAudioFormat(f).setBufferSizeInBytes(rate * 8 / 4)
        if (proj != null) b.setAudioPlaybackCaptureConfig(AudioPlaybackCaptureConfiguration.Builder(proj).addMatchingUsage(AudioAttributes.USAGE_MEDIA).addMatchingUsage(AudioAttributes.USAGE_GAME).addMatchingUsage(AudioAttributes.USAGE_UNKNOWN).build())
        else b.setAudioSource(MediaRecorder.AudioSource.VOICE_RECOGNITION)          // the source with the least processing that every phone has
        rec = b.build()
        if (rec.state != AudioRecord.STATE_INITIALIZED) { rec.release(); throw IllegalStateException("recording could not start") }
        rec.startRecording(); Native.audioStart(rate); Native.audioActive(true)
        Thread({ run() }, "md3-listen").start()
    }
    fun stop() { on = false }

    private fun run() {
        val ch = if (mic) 1 else 2; val x = FloatArray(480 * ch); val y = FloatArray(960); var gain = 1f; var peak = .05f
        try {
            while (on) {
                val n = rec.read(x, 0, x.size, AudioRecord.READ_BLOCKING) / ch
                if (n < 0) break
                var m = 0f
                for (i in 0 until n * ch) m = max(m, abs(x[i]))
                level = max(m, level * .97f)
                if (m > .0005f) silentSince = System.currentTimeMillis()
                // even out quiet rooms and low volume, so the picture always has something to dance to
                peak = max(m, peak * .9985f); val want = min(if (mic) 30f else 6f, .7f / max(peak, .004f)); gain += (want - gain) * (if (want < gain) .3f else .01f)
                for (i in 0 until n) { y[i * 2] = (x[i * ch] * gain).coerceIn(-1f, 1f); y[i * 2 + 1] = (x[i * ch + ch - 1] * gain).coerceIn(-1f, 1f) }
                Native.audioPush(y, n)
            }
        } catch (_: Exception) { }
        try { rec.stop() } catch (_: Exception) { }
        rec.release()
    }
}
