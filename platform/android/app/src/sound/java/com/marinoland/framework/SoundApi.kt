package com.marinoland.framework

import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import android.util.Log
import java.io.FileNotFoundException
import kotlin.math.sin

class SoundApi {
    private var warned = false
    private var active: AudioTrack? = null

    fun play(name: Any?) {
        val sound = name as? String
        if (sound.isNullOrEmpty()) {
            throw IllegalArgumentException("sound.play requires a sound name.")
        }
        if (sound.length >= 4 && sound.endsWith(".wav", ignoreCase = true)) {
            try {
                val clip = pcmFromWav(EmbeddedResources.readBytes(sound))
                playPcm(clip.samples, clip.rate)
                recordLegacy(clip.samples, clip.rate)
            } catch (missing: FileNotFoundException) {
                throw IllegalArgumentException(missing.message)
            } catch (exception: Exception) {
                if (!warned) {
                    Log.w("marino", "Sounds will be silent", exception)
                    warned = true
                }
            }
            return
        }
        val notes = notes(sound) ?: throw IllegalArgumentException("Unknown sound '$sound'.")
        try {
            val pcm = render(notes)
            playPcm(pcm, RATE)
            recordLegacy(pcm, RATE)
        } catch (exception: Exception) {
            if (!warned) {
                Log.w("marino", "Sounds will be silent", exception)
                warned = true
            }
        }
    }

    fun stop() {
        runCatching { AudioEngine.mixer.stopLegacy() }
        val track = active ?: return
        active = null
        runCatching {
            track.pause()
            track.flush()
            track.release()
        }
    }

    private fun recordLegacy(pcm: ShortArray, rate: Int) {
        try {
            val samples = FloatArray(pcm.size) { index -> pcm[index] / 32768f }
            AudioEngine.mixer.playLegacy(SoundClip(samples, rate, 1))
        } catch (_: Exception) {
        }
    }

    private class WavPcm(val samples: ShortArray, val rate: Int)

    private fun pcmFromWav(bytes: ByteArray): WavPcm {
        if (bytes.size < 44 || tag(bytes, 0) != "RIFF" || tag(bytes, 8) != "WAVE") {
            throw IllegalArgumentException("sound clip must be a PCM WAV file.")
        }
        var offset = 12
        var format = 0
        var channels = 0
        var rate = 0
        var bits = 0
        var dataStart = -1
        var dataSize = 0
        while (offset + 8 <= bytes.size) {
            val id = tag(bytes, offset)
            val size = le32(bytes, offset + 4)
            val start = offset + 8
            if (size < 0 || start > bytes.size || start + size > bytes.size) break
            if (id == "fmt ") {
                format = le16(bytes, start)
                channels = le16(bytes, start + 2)
                rate = le32(bytes, start + 4)
                bits = le16(bytes, start + 14)
            } else if (id == "data") {
                dataStart = start
                dataSize = size
            }
            offset = start + size + (size and 1)
        }
        if (format != 1 || channels < 1 || rate < 8000 || dataStart < 0 || (bits != 16 && bits != 8)) {
            throw IllegalArgumentException("sound clip must be a PCM WAV file.")
        }
        val frameBytes = channels * bits / 8
        val frames = if (frameBytes > 0) dataSize / frameBytes else 0
        val samples = ShortArray(frames)
        var cursor = dataStart
        for (frame in 0 until frames) {
            var mixed = 0
            for (channel in 0 until channels) {
                val sample = if (bits == 8) {
                    (bytes[cursor].toInt() and 0xff) - 128
                } else {
                    val low = bytes[cursor].toInt() and 0xff
                    val high = bytes[cursor + 1].toInt()
                    (high shl 8 or low).toShort().toInt()
                }
                mixed += sample
                cursor += bits / 8
            }
            samples[frame] = (mixed / channels).toShort()
        }
        return WavPcm(samples, rate)
    }

    private fun tag(bytes: ByteArray, offset: Int): String =
        String(bytes, offset, 4, Charsets.US_ASCII)

    private fun le16(bytes: ByteArray, offset: Int): Int =
        (bytes[offset].toInt() and 0xff) or ((bytes[offset + 1].toInt() and 0xff) shl 8)

    private fun le32(bytes: ByteArray, offset: Int): Int =
        le16(bytes, offset) or (le16(bytes, offset + 2) shl 16)

    private fun playPcm(pcm: ShortArray, rate: Int) {
        val min = AudioTrack.getMinBufferSize(
            rate,
            AudioFormat.CHANNEL_OUT_MONO,
            AudioFormat.ENCODING_PCM_16BIT
        )
        val bytes = pcm.size * 2
        val bufferSize = if (min > 0) maxOf(bytes, min) else bytes
        val track = AudioTrack.Builder()
            .setAudioAttributes(
                AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_GAME)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                    .build()
            )
            .setAudioFormat(
                AudioFormat.Builder()
                    .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                    .setSampleRate(rate)
                    .setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
                    .build()
            )
            .setBufferSizeInBytes(bufferSize)
            .setTransferMode(AudioTrack.MODE_STATIC)
            .build()
        val written = track.write(pcm, 0, pcm.size)
        if (written < 0 || track.state != AudioTrack.STATE_INITIALIZED) {
            track.release()
            throw IllegalStateException("AudioTrack could not play.")
        }
        track.notificationMarkerPosition = pcm.size
        track.setPlaybackPositionUpdateListener(object : AudioTrack.OnPlaybackPositionUpdateListener {
            override fun onMarkerReached(finished: AudioTrack) {
                if (active === finished) active = null
                finished.release()
            }

            override fun onPeriodicNotification(track: AudioTrack) = Unit
        })
        active?.let { previous ->
            active = null
            runCatching {
                previous.stop()
                previous.release()
            }
        }
        active = track
        track.play()
    }

    private fun notes(name: String): List<Pair<Double, Int>>? = when (name) {
        "tap" -> listOf(740.0 to 50)
        "place" -> listOf(523.0 to 45, 784.0 to 75)
        "conflict" -> listOf(196.0 to 70, 0.0 to 30, 155.0 to 100)
        "clear" -> listOf(440.0 to 40, 294.0 to 70)
        "solved" -> listOf(523.0 to 70, 659.0 to 70, 784.0 to 70, 1046.0 to 140)
        "new" -> listOf(392.0 to 60, 523.0 to 60, 659.0 to 100)
        "denied" -> listOf(140.0 to 110)
        else -> null
    }

    private fun render(notes: List<Pair<Double, Int>>): ShortArray {
        val samples = ArrayList<Short>()
        for ((frequency, milliseconds) in notes) {
            val count = milliseconds * RATE / 1000
            for (sample in 0 until count) {
                val envelope = 1.0 - (sample.toDouble() / count.toDouble())
                val wave = if (frequency == 0.0) {
                    0.0
                } else {
                    sin(2.0 * Math.PI * frequency * sample / RATE)
                }
                val value = (wave * envelope * 0.35 * 32767.0).toInt()
                    .coerceIn(-32768, 32767)
                samples.add(value.toShort())
            }
        }
        return samples.toShortArray()
    }

    private companion object {
        const val RATE = 22050
    }
}
