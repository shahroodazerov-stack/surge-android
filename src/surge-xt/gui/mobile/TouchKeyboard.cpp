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

namespace Surge
{
namespace Mobile
{

namespace
{
constexpr int kMinMidiNote = 0;
constexpr int kMaxMidiNote = 127;

juce::String noteName(int note)
{
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (note < 0 || note > 127)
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

} // namespace

TouchKeyboard::TouchKeyboard()
{
    setOpaque(true);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
}

TouchKeyboard::~TouchKeyboard() { releaseAllNotes(); }

void TouchKeyboard::layoutControls()
{
    auto r = getLocalBounds().toFloat().reduced(6.f);
    wheelPanel = r.removeFromLeft((float)wheelPanelWidth);
    r.removeFromLeft(6.f);

    auto wheels = wheelPanel.reduced(2.f, 6.f);
    auto labels = wheels.removeFromBottom(16.f);
    pitchArea = wheels.removeFromLeft(wheels.getWidth() * 0.5f).reduced(4.f, 0.f);
    modArea = wheels.reduced(4.f, 0.f);
    juce::ignoreUnused(labels);

    topStrip = r.removeFromTop((float)topStripHeight);
    r.removeFromTop(4.f);
    keyArea = r;

    auto top = topStrip;
    octaveDownRect = top.removeFromLeft(46.f);
    top.removeFromLeft(4.f);
    octaveLabelRect = top.removeFromLeft(58.f);
    top.removeFromLeft(4.f);
    octaveUpRect = top.removeFromLeft(46.f);
    top.removeFromLeft(10.f);
    sustainRect = top.removeFromLeft(76.f);
}

void TouchKeyboard::resized()
{
    layoutControls();

    auto available = keyArea.getWidth();
    int wanted = (int)std::floor(available / (7.f * minWhiteKeyWidth));
    int vo = juce::jlimit(2, 5, wanted);
    vo = juce::jmin(vo, juce::jmax(2, 9 - baseOctave));
    if (vo != visibleOctaves)
    {
        releaseAllNotes();
        visibleOctaves = vo;
    }

    rebuildKeys();
}

void TouchKeyboard::setBaseOctave(int octave)
{
    auto o = juce::jlimit(0, 7, octave);
    if (o == baseOctave)
        return;
    releaseAllNotes();
    baseOctave = o;

    int vo = visibleOctaves;
    if (baseOctave + vo > 9)
        vo = juce::jmax(2, 9 - baseOctave);
    visibleOctaves = vo;

    rebuildKeys();
    repaint();
}

void TouchKeyboard::rebuildKeys()
{
    keys.clear();
    if (keyArea.isEmpty())
        return;

    const int baseNote = 12 * (baseOctave + 1);
    const int whiteCount = visibleOctaves * 7 + 1; // plus the closing C
    const float whiteW = keyArea.getWidth() / (float)whiteCount;
    const float blackW = whiteW * 0.62f;

    struct WhiteRef
    {
        int note;
        float x;
    };
    std::vector<WhiteRef> whites;
    whites.reserve((size_t)whiteCount);

    int note = baseNote;
    while ((int)whites.size() < whiteCount && note <= kMaxMidiNote)
    {
        while (note <= kMaxMidiNote && isBlackKey(note))
            ++note;
        if (note > kMaxMidiNote)
            break;
        auto x = keyArea.getX() + (float)whites.size() * whiteW;
        Key k;
        k.note = note;
        k.black = false;
        k.area = juce::Rectangle<float>(x, keyArea.getY(), whiteW, keyArea.getHeight());
        keys.push_back(k);
        whites.push_back({note, x});
        ++note;
    }

    // Black keys sit between their neighbouring white keys.
    for (size_t i = 0; i < whites.size(); ++i)
    {
        int n = whites[i].note;
        int pc = n % 12;
        if (pc != 0 && pc != 2 && pc != 5 && pc != 7 && pc != 9)
            continue;
        int black = n + 1;
        if (black > kMaxMidiNote || isBlackKey(black) == false)
            continue;
        if (i + 1 >= whites.size())
            continue;
        auto cx = whites[i].x + whiteW;
        Key k;
        k.note = black;
        k.black = true;
        k.area = juce::Rectangle<float>(cx - blackW * 0.5f, keyArea.getY(), blackW,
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

int TouchKeyboard::noteAt(juce::Point<float> p) const
{
    // Black keys are painted on top, so test them first.
    for (auto &k : keys)
        if (k.black && k.area.contains(p))
            return k.note;
    for (auto &k : keys)
        if (!k.black && k.area.contains(p))
            return k.note;
    return -1;
}

float TouchKeyboard::velocityAt(juce::Point<float> p,
                                const juce::Rectangle<float> &area) const
{
    // Near the top of the key is soft, near the bottom is hard. This makes it possible
    // to play expressively with a single finger, without a MIDI controller.
    auto t = area.getHeight() > 0.f ? (p.y - area.getY()) / area.getHeight() : 0.7f;
    t = juce::jlimit(0.f, 1.f, t);
    return juce::jlimit(0.12f, 1.f, 0.22f + 0.78f * t);
}

void TouchKeyboard::startNote(int source, int note, float velocity)
{
    auto &t = touches[source];
    if (t.note >= 0 && t.note != note)
        stopNote(source);

    if (note < kMinMidiNote || note > kMaxMidiNote)
        return;

    t.note = note;
    t.zone = Zone::key;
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
    auto note = it->second.note;
    it->second.note = -1;
    if (note < 0)
        return;

    auto ai = activeNotes.find(note);
    if (ai != activeNotes.end())
    {
        if (--ai->second <= 0)
        {
            activeNotes.erase(ai);
            if (onNoteOff)
                onNoteOff(note);
            repaint();
        }
    }
}

void TouchKeyboard::updateKeyTarget(int source, juce::Point<float> p)
{
    auto note = noteAt(p);
    auto it = touches.find(source);
    if (it == touches.end())
        return;
    if (note < 0)
    {
        stopNote(source);
        return;
    }
    if (it->second.note != note)
        startNote(source, note, velocityAt(p, keyArea));
}

void TouchKeyboard::setPitchFromY(float y)
{
    auto cy = pitchArea.getCentreY();
    auto half = juce::jmax(1.f, pitchArea.getHeight() * 0.5f);
    bend = juce::jlimit(-8192, 8191,
                        juce::roundToInt((cy - y) / half * 8192.f));
    if (onPitchBend)
        onPitchBend(bend);
    repaint();
}

void TouchKeyboard::setModFromY(float y)
{
    auto h = juce::jmax(1.f, modArea.getHeight());
    auto t = juce::jlimit(0.f, 1.f, (modArea.getBottom() - y) / h);
    mod = juce::jlimit(0, 127, juce::roundToInt(t * 127.f));
    if (onModWheel)
        onModWheel(mod);
    repaint();
}

void TouchKeyboard::releaseAllNotes()
{
    for (auto &[src, t] : touches)
    {
        juce::ignoreUnused(src);
        t.note = -1;
    }
    // Make sure every held note really gets a note-off, even if the bookkeeping above
    // got out of sync (for example after a page change).
    if (!activeNotes.empty())
    {
        auto notes = activeNotes;
        activeNotes.clear();
        if (onNoteOff)
            for (auto &[note, count] : notes)
            {
                juce::ignoreUnused(count);
                onNoteOff(note);
            }
    }
    touches.clear();
    if (bend != 0)
    {
        bend = 0;
        if (onPitchBend)
            onPitchBend(0);
    }
    repaint();
}

void TouchKeyboard::mouseDown(const juce::MouseEvent &e)
{
    auto p = e.position;
    auto z = zoneAt(p);
    auto src = e.source.getIndex();

    auto &t = touches[src];
    t.zone = z;
    t.pressed = true;

    switch (z)
    {
    case Zone::key:
        if (auto note = noteAt(p); note >= 0)
            startNote(src, note, velocityAt(p, keyArea));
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
    auto src = e.source.getIndex();
    auto it = touches.find(src);
    if (it == touches.end())
        return;

    auto p = e.position;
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
    auto src = e.source.getIndex();
    auto it = touches.find(src);
    if (it == touches.end())
        return;

    if (it->second.zone == Zone::key)
        stopNote(src);

    if (it->second.zone == Zone::pitch)
    {
        bend = 0;
        if (onPitchBend)
            onPitchBend(0);
    }

    touches.erase(it);
    repaint();
}

void TouchKeyboard::mouseExit(const juce::MouseEvent &e)
{
    auto src = e.source.getIndex();
    auto it = touches.find(src);
    if (it == touches.end())
        return;
    if (it->second.zone == Zone::key)
        stopNote(src);
}

void TouchKeyboard::drawKey(juce::Graphics &g, const Key &k) const
{
    bool down = activeNotes.find(k.note) != activeNotes.end();
    auto r = k.area.reduced(0.6f);
    auto radius = k.black ? 4.f : 5.f;

    if (k.black)
    {
        auto top = down ? Colours::accent : juce::Colour(0xff101214);
        auto bottom = down ? Colours::accent.brighter(0.2f) : juce::Colour(0xff2a2d31);
        g.setGradientFill(juce::ColourGradient(top, r.getCentreX(), r.getY(), bottom,
                                               r.getCentreX(), r.getBottom(), false));
        g.fillRoundedRectangle(r, radius);
        g.setColour(juce::Colour(0xff050607));
        g.drawRoundedRectangle(r, radius, 1.f);
    }
    else
    {
        auto top = down ? Colours::accent.brighter(0.25f) : juce::Colour(0xfff2f0ea);
        auto bottom = down ? Colours::accent : juce::Colour(0xffc8c4ba);
        g.setGradientFill(juce::ColourGradient(top, r.getCentreX(), r.getY(), bottom,
                                               r.getCentreX(), r.getBottom(), false));
        g.fillRoundedRectangle(r, radius);
        g.setColour(juce::Colour(0xff5d5a54));
        g.drawRoundedRectangle(r, radius, 1.f);

        if (k.note % 12 == 0)
        {
            g.setColour(down ? juce::Colours::black : juce::Colour(0xff55524c));
            g.setFont(perfFont(juce::jlimit(10.f, 14.f, r.getHeight() * 0.09f),
                               juce::Font::bold));
            g.drawText(noteName(k.note), r.reduced(2.f, 4.f).removeFromBottom(18.f),
                       juce::Justification::centred, false);
        }
    }
}

void TouchKeyboard::paint(juce::Graphics &g)
{
    g.fillAll(Colours::background);

    // Wheels panel
    g.setColour(Colours::panel);
    g.fillRoundedRectangle(wheelPanel, 8.f);
    g.setColour(Colours::outline);
    g.drawRoundedRectangle(wheelPanel, 8.f, 1.f);

    auto drawWheel = [&g](juce::Rectangle<float> a, float value01, bool bipolar,
                          const juce::String &label, bool active) {
        auto track = a.reduced(8.f, 6.f);
        g.setColour(Colours::panelRaised);
        g.fillRoundedRectangle(track, 5.f);

        float from = 0.f, to = value01;
        if (bipolar)
        {
            auto mid = track.getCentreY();
            auto y = track.getBottom() - value01 * track.getHeight();
            g.setColour(Colours::accentDim);
            g.fillRoundedRectangle(track.withTop(mid).withBottom(juce::jmax(mid, y)), 5.f);
            g.setColour(active ? Colours::accent : Colours::textDim);
            g.drawHorizontalLine(juce::roundToInt(y), track.getX() + 2.f, track.getRight() - 2.f);
            g.setColour(Colours::outline);
            g.drawHorizontalLine(juce::roundToInt(mid), track.getX(), track.getRight());
        }
        else
        {
            auto y = track.getBottom() - juce::jlimit(0.f, 1.f, value01) * track.getHeight();
            g.setColour(active ? Colours::accent : Colours::accentDim);
            g.fillRoundedRectangle(track.withTop(y), 5.f);
            g.setColour(Colours::outline);
            g.drawHorizontalLine(juce::roundToInt(track.getY()), track.getX(), track.getRight());
        }
        juce::ignoreUnused(from, to);

        g.setColour(Colours::outline);
        g.drawRoundedRectangle(track, 5.f, 1.f);

        g.setColour(Colours::textDim);
        g.setFont(perfFont(10.f, juce::Font::bold));
        g.drawText(label, a.removeFromBottom(12.f), juce::Justification::centred, false);
    };

    drawWheel(pitchArea, 0.5f + (float)bend / 16384.f, true, "PITCH", bend != 0);
    drawWheel(modArea, (float)mod / 127.f, false, "MOD", mod > 0);

    // Top strip buttons
    auto drawButton = [&g](juce::Rectangle<float> a, const juce::String &text, bool on,
                           bool enabled = true) {
        auto c = on ? Colours::accent : Colours::panelRaised;
        if (!enabled)
            c = Colours::panel;
        g.setColour(c);
        g.fillRoundedRectangle(a, 6.f);
        g.setColour(Colours::outline);
        g.drawRoundedRectangle(a, 6.f, 1.f);
        g.setColour(!enabled ? Colours::textDim.withAlpha(0.5f)
                             : (on ? juce::Colours::black : Colours::text));
        g.setFont(perfFont(15.f, juce::Font::bold));
        g.drawText(text, a, juce::Justification::centred, false);
    };

    drawButton(octaveDownRect, "-", false, baseOctave > 0);
    drawButton(octaveLabelRect, "OCT " + juce::String(baseOctave), false);
    drawButton(octaveUpRect, "+", false, baseOctave < 7);
    drawButton(sustainRect, sustain ? "HOLD ON" : "HOLD", sustain);

    if (topStrip.getRight() > sustainRect.getRight() + 12.f)
    {
        auto hint = topStrip.withLeft(sustainRect.getRight() + 10.f).reduced(4.f, 0.f);
        if (hint.getWidth() > 150.f)
        {
            g.setColour(Colours::textDim);
            g.setFont(perfFont(11.f));
            g.drawText("tap higher = softer, lower = louder", hint,
                       juce::Justification::centredRight, false);
        }
    }

    // Keys
    g.setColour(Colours::panel);
    g.fillRoundedRectangle(keyArea, 8.f);

    for (auto &k : keys)
        if (!k.black)
            drawKey(g, k);
    for (auto &k : keys)
        if (k.black)
            drawKey(g, k);

    g.setColour(Colours::outline);
    g.drawRoundedRectangle(keyArea, 8.f, 1.f);
}

} // namespace Mobile
} // namespace Surge
