// Barbacoa: an electric bass, slow-cooked over a pit. One player with a string, an
// amplifier and a book of lines; MIDI keys either play the string or steer the line.
#pragma once

#include "BarbacoaAmp.h"
#include "BarbacoaLines.h"
#include "BarbacoaString.h"

namespace taqueria
{
enum class BassAttack { fromTone, pick, finger, slap };
enum class BassKeys { playAlong, setRoot, holdRoot };

struct BassTone
{
    BassAttack attack;
    float pickPosition, pickupPosition, sustain, brightDecay;
    bool synth;
    AmpSound amp;
};

// Same order as bassGenres.
inline constexpr std::array<BassTone, 7> bassTones { {
    // Metalcore: picked near the bridge, scooped and gritty, with a tight low end.
    { BassAttack::pick, 0.06f, 0.09f, 7.0f, 0.9f, false,
      { .driveDb = 32, .splitHz = 170, .low = 3.2f, .high = 0.55f, .midHz = 500, .midDb = -5, .presenceHz = 2600, .presenceDb = 6, .cabinetHz = 5600, .level = 0.72f } },
    // Punk Rock: bright pick into a pushed amplifier.
    { BassAttack::pick, 0.10f, 0.13f, 7.0f, 0.8f, false,
      { .driveDb = 22, .splitHz = 110, .low = 1.8f, .high = 0.8f, .midHz = 1300, .midDb = 4, .presenceHz = 2900, .presenceDb = 7, .cabinetHz = 6800, .level = 0.55f } },
    // Alternative Rock: fingers, round lows and a growl in the low mids.
    { BassAttack::finger, 0.17f, 0.18f, 9.0f, 0.5f, false,
      { .driveDb = 18, .splitHz = 130, .low = 1.6f, .high = 0.85f, .midHz = 550, .midDb = 5, .presenceHz = 1700, .presenceDb = 3, .cabinetHz = 3300, .level = 0.72f } },
    // Classic Rock: warm fingers, barely breaking up.
    { BassAttack::finger, 0.22f, 0.24f, 9.0f, 0.3f, false,
      { .driveDb = 5, .splitHz = 100, .low = 1.4f, .high = 0.9f, .midHz = 300, .midDb = 3, .presenceHz = 1200, .presenceDb = 0, .cabinetHz = 1500, .level = 1.05f } },
    // Hardcore: thick fuzz with all of its mids.
    { BassAttack::pick, 0.13f, 0.16f, 6.0f, 0.7f, false,
      { .driveDb = 36, .splitHz = 95, .low = 2.6f, .high = 0.8f, .midHz = 650, .midDb = 5, .presenceHz = 2000, .presenceDb = 2, .cabinetHz = 3000, .level = 0.42f } },
    // Post-Rock: a clean, long-ringing string.
    { BassAttack::pick, 0.18f, 0.12f, 14.0f, 1.4f, false,
      { .driveDb = -2, .splitHz = 90, .low = 1.1f, .high = 1.0f, .midHz = 700, .midDb = -2, .presenceHz = 2800, .presenceDb = 3, .cabinetHz = 4200, .level = 1.0f } },
    // Synth Bass: an oscillator through a closing filter, no string at all.
    { BassAttack::finger, 0.1f, 0.1f, 9.0f, 0.5f, true,
      { .driveDb = 6, .splitHz = 120, .low = 1.0f, .high = 0.8f, .midHz = 600, .midDb = 0, .presenceHz = 2000, .presenceDb = 0, .cabinetHz = 6000, .level = 0.95f } },
} };

struct BarbacoaSettings
{
    int tone = 0;
    BassAttack attack = BassAttack::fromTone;
    float mute = 0.0f, sustain = 0.5f, glideSeconds = 0.04f;
    AmpControls amp;
    bool playLine = true;
    BassKeys keys = BassKeys::playAlong;
    LineSettings line;
};

class BarbacoaEngine
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        for (auto& s : strings)
            s.prepare (sampleRate);
        amp.prepare (sampleRate);
        reset();
    }

    void reset()
    {
        for (auto& s : strings)
            s.reset();
        amp.reset();
        line.reset();
        keyCount = 0;
        pedal = false;
        lastKey = -1;
        bend = bendTarget = wheel = 0.0f;
        owner = Owner::nobody;
        song = {};
        samplesToTick = 0;
        plucks = 0;
        amp.set (bassTones[(std::size_t) settings.tone].amp, settings.amp);
    }

    void set (const BarbacoaSettings& s)
    {
        settings = s;
        settings.tone = std::clamp (s.tone, 0, (int) bassTones.size() - 1);
        amp.set (bassTones[(std::size_t) settings.tone].amp, s.amp);
    }

    // Call at the start of each block, before its MIDI. render() advances the position.
    void setTransport (const SongPosition& s)
    {
        song = s;
        if (owner == Owner::keys && ! keysPlayString())
            silence();
    }

    void noteOn (int note, float velocity)
    {
        bool overlaps = false;
        for (int i = 0; i < keyCount; ++i)
            overlaps = overlaps || keys[(std::size_t) i].down;
        removeKey (note);
        keys[(std::size_t) keyCount++] = { note, true };
        lastKey = note;
        if (! keysPlayString())
            retuneLine();
        else if (overlaps && owner == Owner::keys)
            slide (note, velocity, 0.0f);
        else
        {
            pluck (note, velocity, 0.0f);
            owner = Owner::keys;
        }
    }

    void noteOff (int note)
    {
        for (int i = 0; i < keyCount; ++i)
            if (keys[(std::size_t) i].note == note)
            {
                keys[(std::size_t) i].down = false;
                if (! pedal)
                    letGo();
                return;
            }
    }

    void setPedal (bool down)
    {
        pedal = down;
        if (! down)
            letGo();
    }

    void setBend (float semitones) { bendTarget = semitones; }
    void setWheel (float amount) { wheel = amount; } // palm mute by hand

    void releaseAll()
    {
        keyCount = 0;
        pedal = false;
        silence();
    }

    // Overwrites both buffers.
    void render (float* left, float* right, int numSamples)
    {
        if (numSamples <= 0)
            return;
        auto lineSong = song;
        lineSong.playing = lineRuns();
        int position = 0;
        const auto renderUntil = [&] (int end)
        {
            for (; position < end; ++position)
                renderSample (left[position], right[position]);
        };
        line.process (lineSettings(), lineSong, sampleRate, numSamples,
            [&] (int offset, const BassNote& n)
            {
                renderUntil (offset);
                if (keyCount > 0 ? settings.keys == BassKeys::playAlong : settings.keys == BassKeys::holdRoot)
                    return; // the player took over, or no key opens the line
                const float mute = n.ghost ? 1.0f : (n.muted ? 0.75f : 0.0f);
                if (n.slide && owner == Owner::line)
                    slide (n.note, n.velocity, mute);
                else
                    pluck (n.note, n.velocity, mute);
                owner = Owner::line;
            },
            [&] (int offset)
            {
                renderUntil (offset);
                if (owner == Owner::line)
                    silence();
            });
        renderUntil (numSamples);
        song.beat += numSamples * std::max (1.0, song.bpm) / (60.0 * sampleRate);
    }

    bool isSounding() const { return strings[0].isActive() || strings[1].isActive(); }
    float currentPitch() const { return strings[current].currentPitch(); }
    
    LineSettings lineSettings() const
    {
        auto s = settings.line;
        if (settings.keys == BassKeys::setRoot && lastKey >= 0)
            s.root = lastKey % 12;
        if (settings.keys == BassKeys::holdRoot && keyCount > 0)
            s.root = keys[(std::size_t) keyCount - 1].note % 12;
        return s;
    }
    static StringSound soundOf (const BassTone& tone, BassAttack attack, float sustain)
    {
        StringSound s;
        s.pickPosition = tone.pickPosition;
        s.pickupPosition = tone.pickupPosition;
        s.sustain = tone.sustain * std::exp2 (4.0f * sustain - 2.0f);
        s.brightDecay = tone.brightDecay * std::exp2 (2.0f * sustain - 1.0f);
        s.synth = tone.synth;
        switch (attack == BassAttack::fromTone ? tone.attack : attack)
        {
            case BassAttack::fromTone:
            case BassAttack::pick:   s.attackHz = 9000.0f; s.noise = 0.25f; s.snapCents = 7.0f; break;
            case BassAttack::finger: s.attackHz = 1800.0f; s.noise = 0.05f; s.snapCents = 3.0f; break;
            case BassAttack::slap:
                s.attackHz = 14000.0f;
                s.noise = 0.6f;
                s.snapCents = 18.0f;
                s.pickPosition = 0.04f;
                s.brightDecay *= 1.5f;
                break;
        }
        // Strength of the first harmonics that these two positions leave.
        float sum = 0.0f;
        for (int n = 1; n <= 12; ++n)
        {
            const float h = std::sin (pi * (float) n * s.pickPosition) * std::sin (pi * (float) n * s.pickupPosition) / (float) n;
            sum += h * h;
        }
        s.level = 0.45f / std::sqrt (sum);
        return s;
    }

private:
    enum class Owner { nobody, keys, line };
    struct Key { int note = 0; bool down = false; };

    bool lineRuns() const { return settings.playLine && song.playing; }
    bool keysPlayString() const { return ! lineRuns() || settings.keys == BassKeys::playAlong; }

    void removeKey (int note)
    {
        const auto end = std::remove_if (keys.begin(), keys.begin() + keyCount, [note] (const Key& k) { return k.note == note; });
        keyCount = (int) (end - keys.begin());
    }

    // Forgets lifted keys. The most recent one still held takes the string back.
    void letGo()
    {
        const int before = keyCount > 0 ? keys[(std::size_t) keyCount - 1].note : -1;
        const auto end = std::remove_if (keys.begin(), keys.begin() + keyCount, [] (const Key& k) { return ! k.down; });
        keyCount = (int) (end - keys.begin());
        const int now = keyCount > 0 ? keys[(std::size_t) keyCount - 1].note : -1;
        if (now == before)
            return;
        if (owner == Owner::keys)
        {
            if (now < 0)
                silence();
            else
                slide (now, 0.6f, 0.0f);
        }
        else if (owner == Owner::line && settings.keys == BassKeys::holdRoot)
        {
            if (now < 0)
                silence();
            else
                retuneLine();
        }
    }

    // A key played just after the beat still corrects the note that is sounding.
    void retuneLine()
    {
        if (owner != Owner::line)
            return;
        const int note = line.retuned (lineSettings(), song);
        if (note >= 0 && note != lineNote)
        {
            strings[current].slideTo (note, 0.01f, 0.5f, noteMute);
            lineNote = note;
        }
    }

    float muteFor (float ofNote) const { return std::max ({ ofNote, settings.mute, wheel }); }

    void pluck (int note, float velocity, float mute)
    {
        strings[current].choke();
        current = 1 - current;
        noteMute = muteFor (mute);
        lineNote = note;
        strings[current].pluck (note, velocity, noteMute, soundOf (bassTones[(std::size_t) settings.tone], settings.attack, settings.sustain),
                                bend, (std::uint32_t) ++plucks);
    }

    void slide (int note, float velocity, float mute)
    {
        if (! strings[current].isActive())
            return pluck (note, velocity, mute);
        noteMute = muteFor (mute);
        lineNote = note;
        strings[current].slideTo (note, settings.glideSeconds, velocity, noteMute);
        ++plucks;
    }

    void silence()
    {
        strings[current].release();
        owner = Owner::nobody;
    }

    void renderSample (float& left, float& right)
    {
        if (samplesToTick == 0)
        {
            samplesToTick = BassString::tickSamples;
            bend += 0.15f * (bendTarget - bend);
            for (auto& s : strings)
                s.tick (bend);
            amp.tick();
        }
        --samplesToTick;
        const auto a = strings[0].next(), b = strings[1].next();
        amp.process (a.bridge + b.bridge, a.neck + b.neck, left, right);
    }

    double sampleRate = 44100.0;
    BarbacoaSettings settings;
    SongPosition song;
    std::array<BassString, 2> strings; // the second fades out while the new note starts
    std::size_t current = 0;
    BassAmp amp;
    BassLinePlayer line;
    std::array<Key, 129> keys;
    int keyCount = 0, lastKey = -1, plucks = 0, samplesToTick = 0, lineNote = -1;
    float bend = 0.0f, bendTarget = 0.0f, wheel = 0.0f, noteMute = 0.0f;
    bool pedal = false;
    Owner owner = Owner::nobody;
};
} // namespace taqueria
