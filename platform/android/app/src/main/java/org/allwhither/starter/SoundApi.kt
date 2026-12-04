package org.allwhither.starter

import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import android.util.Log
import kotlin.math.sin

class SoundApi {
    private var warned = false
    private var active: AudioTrack? = null

    fun play(name: Any?) {
        val sound = name as? String
        if (sound.isNullOrEmpty()) {
            throw IllegalArgumentException("sound.play requires a sound name.")
        }
        val notes = notes(sound) ?: throw IllegalArgumentException("Unknown sound '$sound'.")
        try {
            playPcm(render(notes))
        } catch (exception: Exception) {
            if (!warned) {
                Log.w("allwhither", "Sounds will be silent", exception)
                warned = true
            }
        }
    }

    private fun playPcm(pcm: ShortArray) {
        val min = AudioTrack.getMinBufferSize(
            RATE,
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
                    .setSampleRate(RATE)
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
