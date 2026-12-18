#pragma once
#include <SFML/Audio.hpp>
#include <map>

// Pompom's sound, synthesized in code when the app starts (no sound files):
// a cute "hi-hi-hiii!" when it wakes up. Built from short tones - a sine wave + a soft overtone,
// shaped by an envelope, the last one sliding up in pitch.
enum class SoundCue { Hello };

class Sounds {
public:
    Sounds();
    void play(SoundCue cue);
    void setEnabled(bool on) { m_enabled = on; }
    bool isEnabled() const { return m_enabled; }

private:
    std::map<SoundCue, sf::SoundBuffer> m_buffers;
    sf::Sound m_voices[3];   // up to 3 sounds at once
    int m_next = 0;
    bool m_enabled = true;
};
