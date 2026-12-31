package com.milkdrop3.player

object Native {
    init { System.loadLibrary("md3") }
    external fun loadPack(data: ByteArray): Boolean
    external fun presetCount(): Int
    external fun presetName(i: Int): ByteArray
    external fun setMask(allowed: ByteArray)
    external fun contextCreated()
    external fun resize(w: Int, h: Int)
    external fun frame(now: Double, playedFrames: Long)
    external fun audioStart(rate: Int)
    external fun audioActive(on: Boolean)
    external fun audioPush(stereo: FloatArray, frames: Int)
    external fun setParam(key: String, v: Float)
    external fun next()
    external fun prev()
    external fun show(i: Int)
    external fun setDataDir(dir: String)
    external fun breed(action: Int)        // 1 breed, 2 like, 3 skip, 4 forget
    external fun resetSpeed()
    external fun sceneLevel(i: Int): Int   // 0 sharpest .. 4 too heavy for this phone
    /** preset, bpm, fps, w, h, mirror, look, drops, scene, 3D shape, part of song, level, shaders left, votes, likes, scene height, bred, liked */
    external fun status(out: FloatArray)
    external fun error(): ByteArray
}
