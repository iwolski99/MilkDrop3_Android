package com.milkdrop3.player

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.graphics.drawable.Icon
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionManager
import android.os.IBinder

/** Keeps the music (or listening to other apps) going while the app is not on screen. */
class PlayService : Service() {
    override fun onBind(i: Intent?): IBinder? = null
    override fun onCreate() { super.onCreate(); alive = true }
    override fun onDestroy() { alive = false; super.onDestroy() }

    override fun onStartCommand(i: Intent?, flags: Int, id: Int): Int {
        Core.init(this)
        when (i?.action) {
            "toggle" -> Core.toggle(); "next" -> Core.next(true); "prev" -> Core.prev()
            "off" -> { Core.use(Source.FILES); Core.player.play(false) }
            "capture" -> { capture(i); return START_NOT_STICKY }
        }
        show()
        return START_NOT_STICKY
    }

    private fun capture(i: Intent) {
        // Android wants the service in the foreground with this type *before* the permission is used
        startForeground(1, note(), ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION)
        try {
            @Suppress("DEPRECATION") val data = i.getParcelableExtra<Intent>("data")!!
            val p = getSystemService(MediaProjectionManager::class.java)!!.getMediaProjection(i.getIntExtra("code", 0), data)!!
            p.registerCallback(object : MediaProjection.Callback() { override fun onStop() { if (Core.projection === p) { Core.projection = null; if (Core.source == Source.APPS) Core.use(Source.FILES) } } }, Core.main)
            Core.projection = p; Core.use(Source.APPS, p)
        } catch (x: Exception) { Core.say("Can't listen to other apps: ${x.message}"); stopForeground(STOP_FOREGROUND_REMOVE); stopSelf() }
    }

    private fun show() {
        val apps = Core.source == Source.APPS && Core.projection != null
        val music = Core.source == Source.FILES && Core.player.playing
        try {
            startForeground(1, note(), if (apps) ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION else ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK)
        } catch (_: Exception) { }
        if (!apps && !music) {
            // paused: keep the notification so it can be resumed, but let Android close the service if it needs to
            stopForeground(if (Core.source == Source.FILES && Core.player.loaded) STOP_FOREGROUND_DETACH else STOP_FOREGROUND_REMOVE); stopSelf()
        }
    }

    private fun act(name: String, icon: Int, title: String): Notification.Action {
        val pi = PendingIntent.getForegroundService(this, name.hashCode(), Intent(this, PlayService::class.java).setAction(name), PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        return Notification.Action.Builder(Icon.createWithResource(this, icon), title, pi).build()
    }
    private fun note(): Notification {
        val nm = getSystemService(NotificationManager::class.java)!!
        nm.createNotificationChannel(NotificationChannel("play", "Playback", NotificationManager.IMPORTANCE_LOW).apply { setShowBadge(false) })
        val b = Notification.Builder(this, "play").setSmallIcon(R.drawable.ic_music).setVisibility(Notification.VISIBILITY_PUBLIC).setOnlyAlertOnce(true)
            .setContentIntent(PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP), PendingIntent.FLAG_IMMUTABLE))
        if (Core.source == Source.FILES) {
            val t = Core.now
            b.setContentTitle(t?.title ?: "MilkDrop 3").setContentText(t?.artist ?: "").setOngoing(Core.player.playing)
                .addAction(act("prev", R.drawable.ic_prev, "Previous")).addAction(if (Core.player.playing) act("toggle", R.drawable.ic_pause, "Pause") else act("toggle", R.drawable.ic_play, "Play")).addAction(act("next", R.drawable.ic_next, "Next"))
                .setStyle(Notification.MediaStyle().setMediaSession(Core.session.sessionToken).setShowActionsInCompactView(0, 1, 2))
        } else b.setContentTitle("Reacting to what's playing").setOngoing(true).addAction(act("off", R.drawable.ic_close, "Stop"))
        return b.build()
    }

    companion object {
        fun update(c: Context) {
            val need = (Core.source == Source.APPS && Core.projection != null) || (Core.source == Source.FILES && Core.player.playing)
            val i = Intent(c, PlayService::class.java)
            try { if (need) c.startForegroundService(i) else if (alive) c.startService(i) } catch (_: Exception) { }
        }
        @Volatile private var alive = false
    }
}
