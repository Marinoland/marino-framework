package com.marinoland.framework

import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.min

internal class SoundClip(
    val samples: FloatArray,
    val rate: Int,
    val channels: Int,
) {
    val frames: Int get() = samples.size / channels

    init {
        if (rate <= 0 || (channels != 1 && channels != 2) || samples.size % channels != 0) {
            throw IllegalArgumentException("Invalid PCM audio.")
        }
    }

    companion object {
        fun fromWav(data: ByteArray): SoundClip {
            fun u16(at: Int): Int = (data[at].toInt() and 0xff) or ((data[at + 1].toInt() and 0xff) shl 8)
            fun u32(at: Int): Int = u16(at) or (u16(at + 2) shl 16)
            if (data.size < 12 || String(data, 0, 4, Charsets.ISO_8859_1) != "RIFF" ||
                String(data, 8, 4, Charsets.ISO_8859_1) != "WAVE") {
                throw IllegalArgumentException("Audio must be PCM WAV.")
            }
            var rate = 0
            var channels = 0
            var bits = 0
            var samplesAt = -1
            var sampleBytes = 0
            var offset = 12
            while (offset + 8 <= data.size) {
                val id = String(data, offset, 4, Charsets.ISO_8859_1)
                val size = u32(offset + 4)
                if (size < 0 || size > data.size - offset - 8) {
                    throw IllegalArgumentException("Audio must be PCM WAV.")
                }
                if (id == "fmt ") {
                    if (size < 16 || u16(offset + 8) != 1) {
                        throw IllegalArgumentException("Audio must be PCM WAV.")
                    }
                    channels = u16(offset + 10)
                    rate = u32(offset + 12)
                    bits = u16(offset + 22)
                    if ((channels != 1 && channels != 2) || rate <= 0 || (bits != 8 && bits != 16)) {
                        throw IllegalArgumentException("Audio must be 8-bit or 16-bit mono or stereo PCM WAV.")
                    }
                } else if (id == "data") {
                    samplesAt = offset + 8
                    sampleBytes = size
                }
                offset += 8 + size + (size and 1)
            }
            val bytesPer = bits / 8
            if (rate <= 0 || channels == 0 || samplesAt < 0 || bytesPer == 0 ||
                sampleBytes % (channels * bytesPer) != 0) {
                throw IllegalArgumentException("Audio must be PCM WAV.")
            }
            val count = sampleBytes / bytesPer
            val result = FloatArray(count)
            for (index in 0 until count) {
                result[index] = if (bits == 8) {
                    ((data[samplesAt + index].toInt() and 0xff) - 128) / 128f
                } else {
                    val at = samplesAt + index * 2
                    val value = (data[at].toInt() and 0xff) or (data[at + 1].toInt() shl 8)
                    value.toShort() / 32768f
                }
            }
            return SoundClip(result, rate, channels)
        }
    }
}

internal data class VoiceSettings(
    val volume: Double = 1.0,
    val pitch: Double = 1.0,
    val loop: Boolean = false,
    val group: String = "sfx",
    val spatial: Double = 0.0,
    val reference: Double = 5.0,
    val distance: Double = 0.0,
    val pan: Double = 0.0,
)

internal class SoundMixer {
    private class Voice {
        var id: String = ""
        var clip: SoundClip? = null
        var cursor: Double = 0.0
        var settings = VoiceSettings()
    }

    private val voices = Array(32) { Voice() }
    private val legacy = Voice()
    private val groups = mutableMapOf("master" to 1.0, "music" to 1.0, "sfx" to 1.0)
    private var mixed = DoubleArray(0)

    fun mix(group: String, volume: Double) {
        if (group != "master" && group != "music" && group != "sfx") {
            throw IllegalArgumentException("Unknown mix group '$group'.")
        }
        if (!volume.isFinite() || volume < 0.0 || volume > 1.0) {
            throw IllegalArgumentException("volume must be from 0 through 1.")
        }
        groups[group] = volume
    }

    private fun gain(voice: Voice, legacyVoice: Boolean): Double {
        if (legacyVoice) return groups.getValue("master")
        val s = voice.settings
        val span = if (s.reference > 0.0) s.reference else 5.0
        val attenuation = min(1.0, span / maxOf(span, s.distance))
        val group = groups[s.group] ?: 1.0
        return s.volume * group * groups.getValue("master") *
            (1.0 - s.spatial + s.spatial * attenuation)
    }

    private fun clear(voice: Voice) {
        voice.clip = null
        voice.id = ""
        voice.cursor = 0.0
    }

    fun playLegacy(clip: SoundClip) {
        clear(legacy)
        legacy.clip = clip
        legacy.cursor = 0.0
        legacy.settings = VoiceSettings(volume = 1.0, pitch = 1.0, group = "master")
    }

    fun stopLegacy() = clear(legacy)

    fun play(id: String, clip: SoundClip, settings: VoiceSettings) {
        for (old in voices) if (old.id == id) clear(old)
        var voice = voices.firstOrNull { it.clip == null }
        if (voice == null) {
            val quiet = voices.filter { !it.settings.loop }
            voice = if (quiet.isNotEmpty()) quiet.minByOrNull { gain(it, false) }!!
            else voices.minByOrNull { item ->
                val c = item.clip!!
                val pitch = if (item.settings.pitch > 0.0) item.settings.pitch else 1.0
                val left = maxOf(0.0, c.frames - item.cursor)
                left / (c.rate * pitch)
            }!!
        }
        clear(voice)
        voice.id = id
        voice.clip = clip
        voice.cursor = 0.0
        voice.settings = settings
    }

    fun stop(id: String? = null) {
        for (voice in voices) {
            if (voice.clip != null && (id == null || voice.id == id)) clear(voice)
        }
    }

    fun update(id: String, settings: VoiceSettings) {
        for (voice in voices) {
            if (voice.clip != null && voice.id == id) voice.settings = settings
        }
    }

    fun active(): Boolean = legacy.clip != null || voices.any { it.clip != null }

    fun render(frames: Int): ShortArray {
        val output = ShortArray(frames * 2)
        if (mixed.size != output.size) mixed = DoubleArray(output.size) else mixed.fill(0.0)
        for (index in 0..voices.size) {
            val legacyVoice = index == voices.size
            val voice = if (legacyVoice) legacy else voices[index]
            val clip = voice.clip
            if (clip == null || clip.frames == 0) {
                if (clip != null) clear(voice)
                continue
            }
            val settings = voice.settings
            val gate = gain(voice, legacyVoice)
            val pan = settings.pan.coerceIn(-1.0, 1.0) * settings.spatial
            val leftGain = gate * (if (pan > 0.0) 1.0 - pan else 1.0)
            val rightGain = gate * (if (pan < 0.0) 1.0 + pan else 1.0)
            for (frame in 0 until frames) {
                if (voice.cursor >= clip.frames) {
                    if (!settings.loop) {
                        clear(voice)
                        break
                    }
                    voice.cursor = voice.cursor % clip.frames
                }
                val current = voice.cursor.toInt()
                val next = min(current + 1, clip.frames - 1)
                val fraction = voice.cursor - floor(voice.cursor)
                fun sample(channel: Int): Double {
                    val ch = if (clip.channels == 1) 0 else channel
                    val a = clip.samples[current * clip.channels + ch].toDouble()
                    val b = clip.samples[next * clip.channels + ch].toDouble()
                    return a + (b - a) * fraction
                }
                val at = frame * 2
                mixed[at] += sample(0) * leftGain
                mixed[at + 1] += sample(1) * rightGain
                voice.cursor += clip.rate.toDouble() / RATE * settings.pitch
            }
        }
        for (index in output.indices) {
            output[index] = (mixed[index].coerceIn(-1.0, 1.0) * 32767.0).toInt().toShort()
        }
        return output
    }

    companion object {
        const val RATE = 44100
    }
}

internal object AudioEngine {
    val mixer = SoundMixer()
}
