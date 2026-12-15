/*
 * Surge XT - a free and open source hybrid synthesizer,
 * built by Surge Synth Team
 *
 * Learn more at https://surge-synthesizer.github.io/
 *
 * Copyright 2018-2026, various authors, as described in the GitHub
 * transaction log.
 *
 * Surge XT is released under the GNU General Public Licence v3
 * or later (GPL-3.0-or-later). The license is found in the "LICENSE"
 * file in the root of this repository, or at
 * https://www.gnu.org/licenses/gpl-3.0.en.html
 */

#include "TouchKeyboard.h"

#include "PerformanceColours.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace Surge
{
namespace Mobile
{

namespace
{
constexpr int kMinMidiNote = 0;
constexpr int kMaxMidiNote = 127;
constexpr int kMinBaseOctave = -1; // C-1 = MIDI 0
constexpr int kMaxBaseOctave = 9;  // C9 = MIDI 120; G9 = MIDI 127 is the last key
constexpr int kMaxVisibleOctaves = 5;
constexpr float kMinWhiteKeyWidth = 40.f;

juce::String noteName(int note)
{
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (note < kMinMidiNote || note > kMaxMidiNote)
        return {};
    return juce::String(names[note % 12]) + juce::String(note / 12 - 1);
}

bool isBlackKey(int note)
{
    switch (note % 12)
    {
    case 1:
    case 3:
    case 6:
    case 8:
    case 10:
        return true;
    default:
        return false;
    }
}

int computeVisibleOctaves(float keyAreaWidth, int baseOctave)
{
    const int wanted = keyAreaWidth > 0.f
                           ? (int)std::floor(keyAreaWidth / (7.f * kMinWhiteKeyWidth))
                           : 1;
    const int byWidth = juce::jlimit(1, kMaxVisibleOctaves, wanted);
    // Do not show octaves beyond C9; the key builder clips at MIDI note 127 anyway.
    return juce::jmin(byWidth, juce::jmax(1, kMaxBaseOctave - baseOctave));
}

} // namespace

TouchKeyboard::TouchKeyboard()
{
    setOpaque(true);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
}

TouchKeyboard::~TouchKeyboard()
{
    // Deliver note-offs and pedal/pitch resets while the callbacks are still valid,
    // then detach them so nothing can call back into a partially destroyed owner.
    releaseAllNotes();
    onNoteOn = nullptr;
    onNoteOff = nullptr;
    onPitchBend = nullptr;
    onModWheel = nullptr;
    onSustain = nullptr;
}

void TouchKeyboard::visibilityChanged()
{
    // Hiding the docked keyboard or the Perform view must never leave notes or a pedal held.
    if (!isVisible())
        releaseAllNotes();
}

void TouchKeyboard::layoutControls()
{
    auto bounds = getLocalBounds().toFloat();
    if (bounds.getWidth() <= 1.f || bounds.getHeight() <= 1.f)
    {
        wheelPanel = pitchArea = modArea = topStrip = keyArea = {};
        octaveDownRect = octaveLabelRect = octaveUpRect = sustainRect = {};
        return;
    }

    const auto height = bounds.getHeight();
    const auto pad = juce::jlimit(4.f, 8.f, height * 0.035f);
    auto r = bounds.reduced(pad);

    // The wheel panel grows with the keyboard so it stays touchable when docked at ~132dp,
    // but never takes more than a third of the available width on narrow screens.
    const auto wheelWidth = juce::jmin(juce::jlimit(80.f, 112.f, height * 0.66f),
                                       juce::jmax(64.f, r.getWidth() * 0.34f));
    wheelPanel = r.removeFromLeft(wheelWidth);
    r.removeFromLeft(juce::jlimit(4.f, 8.f, pad));

    auto wheels = wheelPanel.reduced(3.f, 5.f);
    auto pitchColumn = wheels.removeFromLeft(wheels.getWidth() * 0.5f);
    pitchArea = pitchColumn.reduced(3.f, 0.f);
    modArea = wheels.reduced(3.f, 0.f);

    const auto stripHeight = juce::jlimit(34.f, 46.f, height * 0.24f);
    topStrip = r.removeFromTop(juce::jmin(stripHeight, juce::jmax(0.f, r.getHeight() * 0.45f)));
    r.removeFromTop(juce::jlimit(3.f, 6.f, pad));

    keyArea = r;
    if (keyArea.getWidth() < 8.f || keyArea.getHeight() < 8.f)
        keyArea = {};

    auto top = topStrip;
    const auto gap = juce::jlimit(3.f, 6.f, top.getHeight() * 0.14f);
    auto octaveButtonWidth = juce::jlimit(40.f, 56.f, top.getHeight() * 1.25f);
    auto octaveLabelWidth = juce::jlimit(54.f, 78.f, top.getHeight() * 1.75f);
    auto sustainWidth = juce::jlimit(70.f, 96.f, top.getHeight() * 2.1f);
    const auto holdGap = gap * 2.f;
    const auto desiredWidth =
        octaveButtonWidth * 2.f + octaveLabelWidth + sustainWidth + gap * 3.f + holdGap;

    if (top.getWidth() > 0.f && desiredWidth > top.getWidth())
    {
        const auto shrink = top.getWidth() / desiredWidth;
        octaveButtonWidth *= shrink;
        octaveLabelWidth *= shrink;
        sustainWidth *= shrink;
    }

    octaveDownRect = top.removeFromLeft(octaveButtonWidth);
    top.removeFromLeft(gap);
    octaveLabelRect = top.removeFromLeft(octaveLabelWidth);
    top.removeFromLeft(gap);
    octaveUpRect = top.removeFromLeft(octaveButtonWidth);
    top.removeFromLeft(holdGap);
    sustainRect = top.removeFromLeft(sustainWidth);
}

void TouchKeyboard::resized()
{
    layoutControls();

    const int vo = computeVisibleOctaves(keyArea.getWidth(), baseOctave);
    if (vo != visibleOctaves)
    {
        releaseAllNotes();
        visibleOctaves = vo;
    }

    rebuildKeys();
}

void TouchKeyboard::setBaseOctave(int octave)
{
    const auto clamped = juce::jlimit(kMinBaseOctave, kMaxBaseOctave, octave);
    if (clamped == baseOctave)
        return;

    releaseAllNotes();
    baseOctave = clamped;
    visibleOctaves = computeVisibleOctaves(keyArea.getWidth(), baseOctave);
    rebuildKeys();
    repaint();
}

void TouchKeyboard::rebuildKeys()
{
    keys.clear();
    if (keyArea.getWidth() <= 1.f || keyArea.getHeight() <= 1.f)
        return;

    const int baseNote = 12 * (baseOctave + 1);
    const int nominalWhiteCount = visibleOctaves * 7 + 1; // plus the closing C

    // Collect the white keys that actually exist in the MIDI range first. Near the top
    // (C8/C9) the range ends at G9, so fewer than nominalWhiteCount keys are available.
    std::vector<int> whiteNotes;
    whiteNotes.reserve((size_t)nominalWhiteCount);
    int note = juce::jlimit(kMinMidiNote, kMaxMidiNote, baseNote);
    while ((int)whiteNotes.size() < nominalWhiteCount && note <= kMaxMidiNote)
    {
        while (note <= kMaxMidiNote && isBlackKey(note))
            ++note;
        if (note > kMaxMidiNote)
            break;
        whiteNotes.push_back(note);
        ++note;
    }

    if (whiteNotes.empty())
        return;

    // Fill the full keyboard width even at the edges of the MIDI range.
    const float whiteW = keyArea.getWidth() / (float)whiteNotes.size();
    const float blackW = juce::jmin(whiteW * 0.68f, juce::jmax(12.f, whiteW * 0.62f));

    for (size_t i = 0; i < whiteNotes.size(); ++i)
    {
        Key k;
        k.note = whiteNotes[i];
        k.black = false;
        k.area = juce::Rectangle<float>(keyArea.getX() + (float)i * whiteW, keyArea.getY(),
                                        whiteW, keyArea.getHeight());
        keys.push_back(k);
    }

    // Black keys sit between their neighbouring white keys.
    for (size_t i = 0; i < whiteNotes.size(); ++i)
    {
        if (i + 1 >= whiteNotes.size())
            continue;

        const int n = whiteNotes[i];
        const int black = n + 1;
        if (black > kMaxMidiNote || !isBlackKey(black))
            continue;

        const auto centreX = keyArea.getX() + (float)(i + 1) * whiteW;
        Key k;
        k.note = black;
        k.black = true;
        k.area = juce::Rectangle<float>(centreX - blackW * 0.5f, keyArea.getY(), blackW,
                                        keyArea.getHeight() * 0.62f);
        keys.push_back(k);
    }
}

TouchKeyboard::Zone TouchKeyboard::zoneAt(juce::Point<float> p) const
{
    if (pitchArea.contains(p))
        return Zone::pitch;
    if (modArea.contains(p))
        return Zone::mod;
    if (octaveDownRect.contains(p))
        return Zone::octaveDown;
    if (octaveUpRect.contains(p))
        return Zone::octaveUp;
    if (sustainRect.contains(p))
        return Zone::sustain;
    if (keyArea.contains(p))
        return Zone::key;
    return Zone::none;
}

const TouchKeyboard::Key *TouchKeyboard::keyAt(juce::Point<float> p) const
{
    if (!keyArea.contains(p))
        return nullptr;

    // Black keys are painted on top, so test them first.
    for (const auto &k : keys)
        if (k.black && k.area.contains(p))
            return &k;
    for (const auto &k : keys)
        if (!k.black && k.area.contains(p))
            return &k;
    return nullptr;
}

float TouchKeyboard::velocityAt(juce::Point<float> p,
                                const juce::Rectangle<float> &area) const
{
    // Vertical position on the key (not the whole keyboard) sets velocity: near the top of
    // a key is soft (~0.2), near its bottom is hard (1.0). Black keys use their own shorter
    // area so the full expressive range is available on them too.
    auto t = area.getHeight() > 0.f ? (p.y - area.getY()) / area.getHeight() : 0.7f;
    t = juce::jlimit(0.f, 1.f, t);
    return juce::jlimit(0.2f, 1.f, 0.2f + 0.8f * t);
}

void TouchKeyboard::startNote(int source, int note, float velocity)
{
    if (note < kMinMidiNote || note > kMaxMidiNote)
    {
        stopNote(source);
        return;
    }

    auto it = touches.find(source);
    if (it != touches.end())
    {
        if (it->second.note == note)
        {
            it->second.zone = Zone::key;
            return;
        }
        if (it->second.note >= 0)
            stopNote(source); // callback may clear the touch table, so re-look up below
    }

    auto &touch = touches[source];
    touch.note = note;
    touch.zone = Zone::key;

    auto &count = activeNotes[note];
    if (count++ == 0)
    {
        if (onNoteOn)
            onNoteOn(note, velocity);
        repaint();
    }
}

void TouchKeyboard::stopNote(int source)
{
    auto it = touches.find(source);
    if (it == touches.end())
        return;

    const auto note = it->second.note;
    it->second.note = -1;
    if (note < kMinMidiNote)
        return;

    auto ai = activeNotes.find(note);
    if (ai == activeNotes.end())
        return;

    if (--ai->second <= 0)
    {
        activeNotes.erase(ai);
        if (onNoteOff)
            onNoteOff(note);
        repaint();
    }
}

void TouchKeyboard::updateKeyTarget(int source, juce::Point<float> p)
{
    auto it = touches.find(source);
    if (it == touches.end())
        return;

    const auto *k = keyAt(p);
    if (k == nullptr)
    {
        stopNote(source);
        return;
    }

    if (it->second.note != k->note || it->second.zone != Zone::key)
        startNote(source, k->note, velocityAt(p, k->area));
}

void TouchKeyboard::setPitchFromY(float y)
{
    const auto centreY = pitchArea.getCentreY();
    const auto halfHeight = juce::jmax(1.f, pitchArea.getHeight() * 0.5f);
    const auto newBend =
        juce::jlimit(-8192, 8191, juce::roundToInt((centreY - y) / halfHeight * 8192.f));
    if (newBend == bend)
        return;

    bend = newBend;
    if (onPitchBend)
        onPitchBend(bend);
    repaint();
}

void TouchKeyboard::setModFromY(float y)
{
    const auto height = juce::jmax(1.f, modArea.getHeight());
    const auto t = juce::jlimit(0.f, 1.f, (modArea.getBottom() - y) / height);
    const auto newMod = juce::jlimit(0, 127, juce::roundToInt(t * 127.f));
    if (newMod == mod)
        return;

    mod = newMod;
    if (onModWheel)
        onModWheel(mod);
    repaint();
}

void TouchKeyboard::resetPitchBend()
{
    if (bend == 0)
        return;

    bend = 0;
    if (onPitchBend)
        onPitchBend(0);
    repaint();
}

void TouchKeyboard::releaseAllNotes()
{
    // Snapshot and clear all state before invoking callbacks, so a callback that hides the
    // keyboard or triggers another release cannot cause duplicate note-offs or stale loops.
    auto notes = activeNotes;
    activeNotes.clear();
    touches.clear();

    const bool hadSustain = sustain;
    const bool hadBend = bend != 0;
    sustain = false;
    bend = 0;

    if (onNoteOff)
        for (const auto &[note, count] : notes)
        {
            juce::ignoreUnused(count);
            onNoteOff(note);
        }

    if (hadSustain && onSustain)
        onSustain(false);
    if (hadBend && onPitchBend)
        onPitchBend(0);

    repaint();
}

void TouchKeyboard::mouseDown(const juce::MouseEvent &e)
{
    const auto p = e.position;
    const auto src = e.source.getIndex();

    // A repeated mouseDown for a tracked source must release its old note first instead of
    // overwriting the touch and leaving that note stuck on.
    auto existing = touches.find(src);
    if (existing != touches.end() && existing->second.note >= 0)
        stopNote(src);

    const auto z = zoneAt(p);
    auto &t = touches[src];
    t.zone = z;
    t.note = -1;

    switch (z)
    {
    case Zone::key:
        if (const auto *k = keyAt(p))
            startNote(src, k->note, velocityAt(p, k->area));
        break;
    case Zone::pitch:
        setPitchFromY(p.y);
        break;
    case Zone::mod:
        setModFromY(p.y);
        break;
    case Zone::octaveDown:
        setBaseOctave(baseOctave - 1);
        break;
    case Zone::octaveUp:
        setBaseOctave(baseOctave + 1);
        break;
    case Zone::sustain:
        sustain = !sustain;
        if (onSustain)
            onSustain(sustain);
        break;
    case Zone::none:
        break;
    }
    repaint();
}

void TouchKeyboard::mouseDrag(const juce::MouseEvent &e)
{
    const auto src = e.source.getIndex();
    auto it = touches.find(src);
    if (it == touches.end())
        return;

    const auto p = e.position;
    switch (it->second.zone)
    {
    case Zone::key:
        updateKeyTarget(src, p);
        break;
    case Zone::pitch:
        setPitchFromY(p.y);
        break;
    case Zone::mod:
        setModFromY(p.y);
        break;
    default:
        break;
    }
}

void TouchKeyboard::mouseUp(const juce::MouseEvent &e)
{
    const auto src = e.source.getIndex();
    auto it = touches.find(src);
    if (it == touches.end())
        return;

    const auto zone = it->second.zone;
    if (zone == Zone::key)
        stopNote(src);
    else if (zone == Zone::pitch)
        resetPitchBend();

    // stopNote/resetPitchBend invoke callbacks which may clear the touch map; erase by key.
    touches.erase(src);
    repaint();
}

void TouchKeyboard::mouseExit(const juce::MouseEvent &e)
{
    const auto src = e.source.getIndex();
    auto it = touches.find(src);
    if (it == touches.end())
        return;

    // Keep the touch tracked: if a held finger slides back onto the keyboard, the drag
    // handler can restart the note (or resume the pitch wheel). Notes and bend stop now.
    if (it->second.zone == Zone::key)
        stopNote(src);
    else if (it->second.zone == Zone::pitch)
        resetPitchBend();
    repaint();
}

void TouchKeyboard::drawKey(juce::Graphics &g, const Key &k) const
{
    const bool down = activeNotes.find(k.note) != activeNotes.end();
    auto r = k.area.reduced(0.75f);
    if (r.getWidth() <= 1.f || r.getHeight() <= 1.f)
        return;

    const auto radius = juce::jlimit(3.f, 7.f, juce::jmin(r.getWidth(), r.getHeight()) * 0.12f);

    if (k.black)
    {
        const auto top = down ? Colours::accent : juce::Colour(0xff101214);
        const auto bottom = down ? Colours::accent.brighter(0.2f) : juce::Colour(0xff2a2d31);
        g.setGradientFill(juce::ColourGradient(top, r.getCentreX(), r.getY(), bottom,
                                               r.getCentreX(), r.getBottom(), false));
        g.fillRoundedRectangle(r, radius);
        g.setColour(down ? Colours::accent.brighter(0.4f) : juce::Colour(0xff050607));
        g.drawRoundedRectangle(r, radius, 1.f);
    }
    else
    {
        const auto top = down ? Colours::accent.brighter(0.25f) : juce::Colour(0xfff2f0ea);
        const auto bottom = down ? Colours::accent : juce::Colour(0xffc8c4ba);
        g.setGradientFill(juce::ColourGradient(top, r.getCentreX(), r.getY(), bottom,
                                               r.getCentreX(), r.getBottom(), false));
        g.fillRoundedRectangle(r, radius);
        g.setColour(down ? Colours::accent.brighter(0.3f) : juce::Colour(0xff5d5a54));
        g.drawRoundedRectangle(r, radius, 1.f);

        if (k.note % 12 == 0 && r.getWidth() >= 18.f && r.getHeight() >= 30.f)
        {
            const auto labelHeight = juce::jlimit(12.f, 20.f, r.getHeight() * 0.16f);
            auto label = r.reduced(2.f, 2.f).removeFromBottom(labelHeight);
            g.setColour(down ? juce::Colours::black : juce::Colour(0xff55524c));
            g.setFont(perfFont(juce::jlimit(9.f, 14.f, labelHeight * 0.8f), juce::Font::bold));
            g.drawFittedText(noteName(k.note), label.toNearestInt(),
                             juce::Justification::centred, 1);
        }
    }
}

void TouchKeyboard::paint(juce::Graphics &g)
{
    g.fillAll(Colours::background);

    if (wheelPanel.getWidth() > 1.f && wheelPanel.getHeight() > 1.f)
    {
        const auto wheelCorner = juce::jlimit(6.f, 10.f, wheelPanel.getHeight() * 0.07f);
        g.setColour(Colours::panel);
        g.fillRoundedRectangle(wheelPanel, wheelCorner);
        g.setColour(Colours::outline);
        g.drawRoundedRectangle(wheelPanel, wheelCorner, 1.f);

        auto drawWheel = [&g](juce::Rectangle<float> a, float value01, bool bipolar,
                              const juce::String &label, bool active) {
            if (a.getWidth() < 6.f || a.getHeight() < 20.f)
                return;

            // Reserve a label strip under the track so the text never overlaps the fill.
            const auto labelHeight = juce::jlimit(10.f, 15.f, a.getHeight() * 0.16f);
            auto labelArea = a.removeFromBottom(labelHeight).reduced(1.f, 0.f);

            const auto trackPadX = juce::jlimit(4.f, 9.f, a.getWidth() * 0.2f);
            const auto trackPadY = juce::jlimit(3.f, 8.f, a.getHeight() * 0.06f);
            auto track = a.reduced(trackPadX, trackPadY);
            if (track.getWidth() <= 2.f || track.getHeight() <= 2.f)
                return;

            const auto trackRadius = juce::jlimit(3.f, 6.f, track.getWidth() * 0.25f);
            g.setColour(Colours::panelRaised);
            g.fillRoundedRectangle(track, trackRadius);

            value01 = juce::jlimit(0.f, 1.f, value01);
            if (bipolar)
            {
                const auto mid = track.getCentreY();
                const auto y = track.getBottom() - value01 * track.getHeight();
                const auto top = juce::jmin(mid, y);
                const auto bottom = juce::jmax(mid, y);
                if (bottom > top + 0.5f)
                {
                    g.setColour(Colours::accentDim);
                    g.fillRoundedRectangle(track.withTop(top).withBottom(bottom), trackRadius);
                }
                g.setColour(active ? Colours::accent : Colours::textDim);
                g.drawHorizontalLine(juce::roundToInt(y), track.getX() + 2.f,
                                     track.getRight() - 2.f);
                g.setColour(Colours::outline);
                g.drawHorizontalLine(juce::roundToInt(mid), track.getX(), track.getRight());
            }
            else
            {
                const auto y = track.getBottom() - value01 * track.getHeight();
                if (track.getBottom() - y > 0.5f)
                {
                    g.setColour(active ? Colours::accent : Colours::accentDim);
                    g.fillRoundedRectangle(track.withTop(y), trackRadius);
                }
                g.setColour(Colours::outline);
                g.drawHorizontalLine(juce::roundToInt(track.getY()), track.getX(),
                                     track.getRight());
            }

            g.setColour(Colours::outline);
            g.drawRoundedRectangle(track, trackRadius, 1.f);

            g.setColour(active ? Colours::accent : Colours::textDim);
            g.setFont(perfFont(juce::jlimit(9.f, 12.f, labelHeight * 0.9f), juce::Font::bold));
            g.drawFittedText(label, labelArea.toNearestInt(), juce::Justification::centred, 1);
        };

        drawWheel(pitchArea, 0.5f + (float)bend / 16384.f, true, "PITCH", bend != 0);
        drawWheel(modArea, (float)mod / 127.f, false, "MOD", mod > 0);
    }

    auto drawTopButton = [&g](juce::Rectangle<float> a, const juce::String &text, bool on,
                              bool enabled = true, bool interactive = true) {
        if (a.getWidth() <= 1.f || a.getHeight() <= 1.f)
            return;

        const auto radius = juce::jlimit(5.f, 8.f, a.getHeight() * 0.18f);
        if (interactive)
        {
            g.setColour(!enabled ? Colours::panel : (on ? Colours::accent : Colours::panelRaised));
            g.fillRoundedRectangle(a, radius);
            g.setColour(Colours::outline);
            g.drawRoundedRectangle(a, radius, 1.f);
        }
        else
        {
            g.setColour(Colours::panel.withAlpha(0.7f));
            g.fillRoundedRectangle(a, radius);
        }

        g.setColour(!enabled ? Colours::textDim.withAlpha(0.5f)
                             : (on ? juce::Colours::black : Colours::text));
        g.setFont(perfFont(juce::jlimit(11.f, 15.f, a.getHeight() * 0.44f), juce::Font::bold));
        g.drawFittedText(text, a.reduced(3.f, 0.f).toNearestInt(),
                         juce::Justification::centred, 1);
    };

    if (!topStrip.isEmpty())
    {
        drawTopButton(octaveLabelRect, "OCT " + juce::String(baseOctave), false, true, false);
        drawTopButton(octaveDownRect, "-", false, baseOctave > kMinBaseOctave);
        drawTopButton(octaveUpRect, "+", false, baseOctave < kMaxBaseOctave);
        drawTopButton(sustainRect, sustain ? "HOLD ON" : "HOLD", sustain);

        const auto hint = topStrip.withLeft(sustainRect.getRight() + 10.f).reduced(2.f, 0.f);
        if (hint.getWidth() > 160.f && topStrip.getHeight() >= 24.f)
        {
            g.setColour(Colours::textDim);
            g.setFont(perfFont(juce::jlimit(9.f, 11.f, topStrip.getHeight() * 0.3f)));
            g.drawFittedText("tap higher = softer, lower = louder", hint.toNearestInt(),
                             juce::Justification::centredRight, 1, 0.8f);
        }
    }

    if (!keyArea.isEmpty())
    {
        const auto keyCorner = juce::jlimit(6.f, 10.f, keyArea.getHeight() * 0.07f);
        g.setColour(Colours::panel);
        g.fillRoundedRectangle(keyArea, keyCorner);

        for (const auto &k : keys)
            if (!k.black)
                drawKey(g, k);
        for (const auto &k : keys)
            if (k.black)
                drawKey(g, k);

        g.setColour(Colours::outline);
        g.drawRoundedRectangle(keyArea, keyCorner, 1.f);
    }
}

} // namespace Mobile
} // namespace Surge
