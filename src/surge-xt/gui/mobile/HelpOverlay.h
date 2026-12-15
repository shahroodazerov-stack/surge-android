/*
 * Surge XT - a free and open source hybrid synthesizer,
 * built by Surge Synth Team
 *
 * Learn more at https://surge-synthesizer.github.io/
 *
 * Copyright 2018-2024, various authors, as described in the GitHub
 * transaction log.
 *
 * Surge XT is released under the GNU General Public Licence v3
 * or later (GPL-3.0-or-later). The license is found in the "LICENSE"
 * file in the root of this repository, or at
 * https://www.gnu.org/licenses/gpl-3.0.en.html
 *
 * All source for Surge XT is available at
 * https://github.com/surge-synthesizer/surge
 */

#ifndef SURGE_SRC_SURGE_XT_GUI_MOBILE_HELPOVERLAY_H
#define SURGE_SRC_SURGE_XT_GUI_MOBILE_HELPOVERLAY_H

#include <limits>
#include <string>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "PerformanceColours.h"

namespace Surge
{
namespace Mobile
{

/*
 * A compact help panel for landscape phones and tablets: sections flow into two columns
 * when there's room, with small text and tight spacing, and the panel scrolls if it
 * still doesn't fit.
 */
class HelpOverlay : public juce::Component
{
  public:
    struct Section
    {
        std::string title, body;
    };

    HelpOverlay(std::string titleText, std::vector<Section> s)
        : title(std::move(titleText)), sections(std::move(s))
    {
        okButton.setColour(juce::TextButton::buttonColourId, Colours::accent);
        okButton.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
        okButton.onClick = [this]() { setVisible(false); };
        addAndMakeVisible(okButton);

        viewport.setViewedComponent(&content, false);
        viewport.setScrollBarsShown(true, false);
        viewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all);
        addAndMakeVisible(viewport);
    }

    void show()
    {
        setVisible(true);
        toFront(false);
        viewport.setViewPosition(0, 0);
    }

    void paint(juce::Graphics &g) override
    {
        g.fillAll(juce::Colours::black.withAlpha(0.55f));
        g.setColour(Colours::panel);
        g.fillRoundedRectangle(panel.toFloat(), 10.f);
        g.setColour(Colours::outline);
        g.drawRoundedRectangle(panel.toFloat(), 10.f, 1.f);

        g.setColour(Colours::text);
        g.setFont(perfFont(juce::jlimit(15.f, 18.f, header.getHeight() * 0.5f),
                           juce::Font::bold));
        g.drawFittedText(title, header, juce::Justification::centredLeft, 1);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(12, 8);
        if (b.getWidth() <= 0 || b.getHeight() <= 0)
        {
            panel = header = {};
            viewport.setBounds({});
            return;
        }

        const int w = juce::jmin(b.getWidth(), 1000);
        panel = juce::Rectangle<int>(0, 0, w, b.getHeight()).withCentre({b.getCentreX(), b.getCentreY()});

        auto r = panel.reduced(14, 10);
        const int headerH = juce::jlimit(32, 40, r.getHeight() / 8);
        auto body = r;
        body.removeFromTop(juce::jmin(headerH, body.getHeight()));
        if (body.getHeight() > 0)
            body.removeFromTop(4);

        const int scrollBarW = juce::jmax(0, viewport.getScrollBarThickness());
        const int contentW = juce::jmax(80, body.getWidth() - scrollBarW);
        content.layout(sections, contentW);

        // Shrink the panel to the content when it is short, keeping the height that was
        // reserved for the header so the title and OK button do not jump on resize.
        const int spare = body.getHeight() - content.getHeight();
        if (spare > 0)
        {
            const int newH = juce::jmax(16, panel.getHeight() - spare);
            panel = juce::Rectangle<int>(0, 0, w, newH)
                        .withCentre({b.getCentreX(), b.getCentreY()});
            r = panel.reduced(14, 10);
        }

        auto headerRow = r.removeFromTop(juce::jmin(headerH, r.getHeight()));
        const int okW = juce::jlimit(76, 96, headerRow.getWidth() / 5);
        okButton.setBounds(headerRow.removeFromRight(okW).reduced(0, 2));
        header = headerRow;
        if (r.getHeight() > 0)
            r.removeFromTop(4);
        viewport.setBounds(r);
    }

    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!panel.contains(e.getPosition()))
            setVisible(false);
    }

  private:
    struct Content : public juce::Component
    {
        static constexpr float titleSize = 15.f, bodySize = 14.f;
        static constexpr int colGap = 24, sectionGap = 10;

        struct Placed
        {
            juce::TextLayout layout;
            juce::Rectangle<float> area;
        };
        std::vector<Placed> placed;

        void layout(const std::vector<Section> &sections, int width)
        {
            placed.clear();
            width = juce::jmax(1, width);
            if (sections.empty())
            {
                setSize(width, 1);
                repaint();
                return;
            }

            const int cols = (width >= 680 && sections.size() > 1) ? 2 : 1;
            const float colW = (float)(width - (cols - 1) * colGap) / cols;

            std::vector<juce::TextLayout> layouts;
            std::vector<float> heights;
            layouts.reserve(sections.size());
            heights.reserve(sections.size());
            for (auto &s : sections)
            {
                juce::AttributedString as;
                as.append(s.title + "\n", perfFont(titleSize, juce::Font::bold), Colours::accent);
                as.append(s.body, perfFont(bodySize), Colours::text);
                as.setLineSpacing(2.f);
                juce::TextLayout tl;
                tl.createLayout(as, colW);
                heights.push_back(tl.getHeight());
                layouts.push_back(std::move(tl));
            }

            float maxY = 0;
            if (cols == 1)
            {
                float y = 0;
                for (size_t i = 0; i < layouts.size(); ++i)
                {
                    placed.push_back({layouts[i], {0.f, y, colW, heights[i]}});
                    y += heights[i] + sectionGap;
                }
                maxY = layouts.empty() ? 0.f : y - sectionGap;
            }
            else
            {
                // Pick the split point that balances the two columns most closely.
                const int n = (int)layouts.size();
                int bestSplit = 1;
                float bestMax = std::numeric_limits<float>::max();
                for (int split = 1; split < n; ++split)
                {
                    float h0 = 0.f, h1 = 0.f;
                    for (int i = 0; i < split; ++i)
                        h0 += heights[(size_t)i];
                    for (int i = split; i < n; ++i)
                        h1 += heights[(size_t)i];
                    h0 += (split - 1) * sectionGap;
                    h1 += (n - split - 1) * sectionGap;
                    const float m = juce::jmax(h0, h1);
                    if (m < bestMax)
                    {
                        bestMax = m;
                        bestSplit = split;
                    }
                }

                float y = 0.f;
                for (int i = 0; i < bestSplit; ++i)
                {
                    placed.push_back({layouts[(size_t)i], {0.f, y, colW, heights[(size_t)i]}});
                    y += heights[(size_t)i] + sectionGap;
                }
                if (bestSplit > 0)
                    maxY = juce::jmax(maxY, y - sectionGap);

                y = 0.f;
                const float x = colW + colGap;
                for (int i = bestSplit; i < n; ++i)
                {
                    placed.push_back({layouts[(size_t)i], {x, y, colW, heights[(size_t)i]}});
                    y += heights[(size_t)i] + sectionGap;
                }
                if (bestSplit < n)
                    maxY = juce::jmax(maxY, y - sectionGap);
            }

            setSize(width, juce::jmax(1, (int)std::ceil(maxY)));
            repaint();
        }

        void paint(juce::Graphics &g) override
        {
            for (auto &p : placed)
                p.layout.draw(g, p.area);
        }
    };

    std::string title;
    std::vector<Section> sections;
    juce::TextButton okButton{"OK"};
    juce::Viewport viewport;
    Content content;
    juce::Rectangle<int> panel, header;
};

} // namespace Mobile
} // namespace Surge

#endif // SURGE_SRC_SURGE_XT_GUI_MOBILE_HELPOVERLAY_H
