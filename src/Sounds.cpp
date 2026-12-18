#include "Sounds.h"
#include <cmath>
#include <vector>

namespace {

const unsigned RATE = 44100;
const float TWO_PI = 6.2831853f;

// Adds one tone to the sample buffer. The pitch slides from f0 to f1; `wobble` adds vibrato.
void tone(std::vector<float>& out, float start, float duration, float f0, float f1, float volume, float wobble = 0.f) {
    size_t first = static_cast<size_t>(start * RATE);
    size_t count = static_cast<size_t>(duration * RATE);
    if (out.size() < first + count) out.resize(first + count, 0.f);
    float phase = 0.f;
    for (size_t i = 0; i < count; ++i) {
        float t = static_cast<float>(i) / RATE;
        float p = t / duration;
        float f = f0 + (f1 - f0) * p + wobble * std::sin(TWO_PI * 9.f * t);
        phase += TWO_PI * f / RATE;
        // Sine + a bit of the octave = soft, slightly "electronic" timbre
        float s = std::sin(phase) + 0.25f * std::sin(2.f * phase) + 0.08f * std::sin(3.f * phase);
        // Envelope: 6 ms fade-in, then an exponential fade-out
        float env = std::min(1.f, t / 0.006f) * std::exp(-3.5f * p);
        out[first + i] += s * env * volume;
    }
}

sf::SoundBuffer toBuffer(const std::vector<float>& samples) {
    std::vector<sf::Int16> pcm(samples.size());
    for (size_t i = 0; i < samples.size(); ++i)
        pcm[i] = static_cast<sf::Int16>(std::tanh(samples[i]) * 32767.f * 0.9f);   // tanh = gentle limiter
    sf::SoundBuffer buffer;
    buffer.loadFromSamples(pcm.data(), pcm.size(), 1, RATE);
    return buffer;
}

} // namespace

Sounds::Sounds() {
    std::vector<float> s;

    s.clear();   // Hello: three rising notes, the last one slides up ("hi-hi-hiii!")
    tone(s, 0.00f, 0.09f, 660.f, 660.f, 0.5f);
    tone(s, 0.09f, 0.09f, 880.f, 880.f, 0.5f);
    tone(s, 0.18f, 0.22f, 1100.f, 1480.f, 0.5f);
    m_buffers[SoundCue::Hello] = toBuffer(s);

    for (auto& v : m_voices) v.setVolume(35.f);   // cute, not loud
}

void Sounds::play(SoundCue cue) {
    if (!m_enabled) return;
    sf::Sound& voice = m_voices[m_next];
    m_next = (m_next + 1) % 3;
    voice.setBuffer(m_buffers[cue]);
    voice.play();
}
