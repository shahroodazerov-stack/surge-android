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

#ifndef SURGE_SRC_SURGE_XT_GUI_MOBILE_TOUCHKEYBOARD_H
#define SURGE_SRC_SURGE_XT_GUI_MOBILE_TOUCHKEYBOARD_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <vector>

namespace Surge
{
namespace Mobile
{

/*
 * A large, multi-touch piano keyboard with pitch-bend and mod wheels, built for phones
 * and tablets. Every finger is tracked independently, dragging a finger glides between
 * notes, and the vertical touch position within a key sets velocity (tapping higher on a
 * key is softer, tapping lower is louder).
 *
 * It deliberately has no dependency on the rest of the GUI: the Perform view and the
 * docked full-editor keyboard route its callbacks into SurgeSynthProcessor's UI-to-audio
 * MIDI queue.
 */
class TouchKeyboard : public juce::Component
{
  public:
    TouchKeyboard();
    ~TouchKeyboard() override;

    std::function<void(int note, float velocity)> onNoteOn;
    std::function<void(int note)> onNoteOff;
    std::function<void(int bend)> onPitchBend; // -8192 .. 8191
    std::function<void(int mod)> onModWheel;   // 0 .. 127
    std::function<void(bool)> onSustain;

    void paint(juce::Graphics &g) override;
    void resized() override;
    void visibilityChanged() override;

    void mouseDown(const juce::MouseEvent &e) override;
    void mouseDrag(const juce::MouseEvent &e) override;
    void mouseUp(const juce::MouseEvent &e) override;
    void mouseExit(const juce::MouseEvent &e) override;

    // Release every held note, lift the sustain pedal and recenter pitch bend.
    void releaseAllNotes();

    // baseOctave is the octave of the leftmost C key, from -1 (C-1, MIDI 0) to 9 (C9, MIDI 120).
    void setBaseOctave(int octave);
    int getBaseOctave() const { return baseOctave; }

    // Number of octaves currently visible, based on width (1..5).
    int getVisibleOctaves() const { return visibleOctaves; }

  private:
    struct Key
    {
        int note{0};
        bool black{false};
        juce::Rectangle<float> area;
    };

    enum class Zone
    {
        none,
        key,
        pitch,
        mod,
        octaveDown,
        octaveUp,
        sustain
    };

    struct Touch
    {
        Zone zone{Zone::none};
        int note{-1};
    };

    void rebuildKeys();
    void layoutControls();
    Zone zoneAt(juce::Point<float> p) const;
    const Key *keyAt(juce::Point<float> p) const;
    float velocityAt(juce::Point<float> p, const juce::Rectangle<float> &keyArea) const;
    void startNote(int source, int note, float velocity);
    void stopNote(int source);
    void updateKeyTarget(int source, juce::Point<float> p);
    void setPitchFromY(float y);
    void setModFromY(float y);
    void resetPitchBend();
    void drawKey(juce::Graphics &g, const Key &k) const;

    std::vector<Key> keys;
    std::map<int, Touch> touches;
    std::map<int, int> activeNotes; // note -> finger count

    int baseOctave{3};
    int visibleOctaves{3};
    int bend{0};
    int mod{0};
    bool sustain{false};

    juce::Rectangle<float> wheelPanel, pitchArea, modArea, topStrip, keyArea;
    juce::Rectangle<float> octaveDownRect, octaveLabelRect, octaveUpRect, sustainRect;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TouchKeyboard)
};

} // namespace Mobile
} // namespace Surge

#endif // SURGE_SRC_SURGE_XT_GUI_MOBILE_TOUCHKEYBOARD_H
