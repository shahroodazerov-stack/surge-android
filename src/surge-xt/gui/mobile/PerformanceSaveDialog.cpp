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

#include "PerformanceSaveDialog.h"
#include "PerformanceColours.h"

#include "SurgeSynthesizer.h"
#include "SurgeStorage.h"

#include <algorithm>
#include <cstdint>
#include <set>

namespace Surge
{
namespace Mobile
{

namespace
{
bool isValidPatchName(const std::string &name)
{
    if (name.empty() || name == "." || name == "..")
        return false;
    for (unsigned char c : name)
        if (c < 32 || c == 127 || c == '/' || c == '\\' || c == ':')
            return false;
    return true;
}

bool isValidCategoryPath(const std::string &category)
{
    if (category.empty())
        return false;
    for (unsigned char c : category)
        if (c < 32 || c == 127 || c == '\\' || c == ':')
            return false;

    size_t start = 0;
    while (true)
    {
        auto pos = category.find('/', start);
        auto part = category.substr(start, pos == std::string::npos ? std::string::npos : pos - start);
        if (part.empty() || part == "." || part == "..")
            return false;
        if (pos == std::string::npos)
            break;
        start = pos + 1;
    }
    return true;
}

void styleEditor(juce::TextEditor &ed, const juce::String &placeholder)
{
    ed.setFont(perfFont(17.f));
    ed.setIndents(10, 0);
    ed.setJustification(juce::Justification::centredLeft);
    ed.setTextToShowWhenEmpty(placeholder, Colours::textDim);
    ed.setColour(juce::TextEditor::backgroundColourId, Colours::panelRaised);
    ed.setColour(juce::TextEditor::textColourId, Colours::text);
    ed.setColour(juce::TextEditor::outlineColourId, Colours::outline);
    ed.setColour(juce::TextEditor::focusedOutlineColourId, Colours::accent);
    ed.setColour(juce::TextEditor::highlightColourId, Colours::accentDim);
    ed.setColour(juce::CaretComponent::caretColourId, Colours::accent);
}

std::string trimmed(const juce::TextEditor &ed) { return ed.getText().trim().toStdString(); }
} // namespace

PerformanceSaveDialog::PerformanceSaveDialog(std::function<SurgeSynthesizer *()> synthGetter)
    : getSynth(std::move(synthGetter))
{
    setInterceptsMouseClicks(true, true);
    setWantsKeyboardFocus(true);

    styleEditor(nameEd, "Patch name");
    styleEditor(categoryEd, "Category");
    styleEditor(authorEd, "Author");
    styleEditor(commentEd, "Comment");

    // Return moves through the fields, then saves
    nameEd.onReturnKey = [this]() { categoryEd.grabKeyboardFocus(); };
    categoryEd.onReturnKey = [this]() { authorEd.grabKeyboardFocus(); };
    authorEd.onReturnKey = [this]() { commentEd.grabKeyboardFocus(); };
    commentEd.onReturnKey = [this]() { save(); };

    for (auto *ed : {&nameEd, &categoryEd, &authorEd, &commentEd})
    {
        ed->setSelectAllWhenFocused(false);
        ed->onEscapeKey = [this]() { close(); };
        addAndMakeVisible(*ed);
    }
    // Changing where the patch goes means the overwrite check has to happen again
    nameEd.onTextChange = [this]() { resetConfirmation(); };
    categoryEd.onTextChange = [this]() { resetConfirmation(); };

    saveButton.onClick = [this]() { save(); };
    cancelButton.onClick = [this]() { close(); };
    categoryButton.onClick = [this]() { showCategoryMenu(); };
    addAndMakeVisible(saveButton);
    addAndMakeVisible(cancelButton);
    addAndMakeVisible(categoryButton);
}

void PerformanceSaveDialog::open()
{
    auto s = getSynth ? getSynth() : nullptr;
    if (!s)
        return;

    auto &patch = s->storage.getPatch();
    nameEd.setText(patch.name, juce::dontSendNotification);
    categoryEd.setText(patch.category, juce::dontSendNotification);
    authorEd.setText(patch.author, juce::dontSendNotification);
    commentEd.setText(patch.comment, juce::dontSendNotification);
    confirmOverwrite = false;
    saveButton.setButtonText("Save");
    setMessage("Saves to your user patches folder", false);

    setVisible(true);
    toFront(true);
    nameEd.grabKeyboardFocus();
    nameEd.selectAll();
}

void PerformanceSaveDialog::close()
{
    // Drop focus so the on-screen keyboard goes away
    if (auto *f = juce::Component::getCurrentlyFocusedComponent(); f && isParentOf(f))
        f->giveAwayKeyboardFocus();
    setVisible(false);
    if (onClose)
        onClose();
}

void PerformanceSaveDialog::setMessage(const std::string &m, bool isError)
{
    message = m;
    messageIsError = isError;
    repaint();
}

void PerformanceSaveDialog::resetConfirmation()
{
    bool changed = false;
    if (confirmOverwrite)
    {
        confirmOverwrite = false;
        saveButton.setButtonText("Save");
        changed = true;
    }
    if (changed || messageIsError)
        setMessage("Saves to your user patches folder", false);
}

void PerformanceSaveDialog::showCategoryMenu()
{
    auto s = getSynth ? getSynth() : nullptr;
    if (!s)
        return;
    auto &st = s->storage;

    // Your own categories first, then the factory and third party ones. Walk the
    // canonical category ordering (the first* fields are ordering boundaries) instead
    // of assuming category ids share that placement.
    std::vector<std::string> user, other;
    std::set<std::string> seen;
    auto collect = [&st, &seen](int categoryId, std::vector<std::string> &dest) {
        if (categoryId < 0 || categoryId >= (int)st.patch_category.size())
            return;
        const auto &name = st.patch_category[categoryId].name;
        if (name.empty() || !seen.insert(name).second)
            return;
        dest.push_back(name);
    };
    const auto &ordering = st.patchCategoryOrdering;
    if (!ordering.empty())
    {
        int tp = juce::jlimit(0, (int)ordering.size(), st.firstThirdPartyCategory);
        int us = juce::jlimit(tp, (int)ordering.size(), st.firstUserCategory);
        for (int i = us; i < (int)ordering.size(); ++i)
            collect(ordering[i], user);
        for (int i = 0; i < us; ++i)
            collect(ordering[i], other);
    }
    else
    {
        for (int i = 0; i < (int)st.patch_category.size(); ++i)
            collect(i, i >= st.firstUserCategory ? user : other);
    }
    std::sort(user.begin(), user.end());
    std::sort(other.begin(), other.end());

    juce::PopupMenu menu;
    auto add = [this, &menu](const std::string &c) {
        menu.addItem(c, [this, c]() {
            categoryEd.setText(c, juce::sendNotification);
            resetConfirmation();
        });
    };
    if (!user.empty())
    {
        menu.addSectionHeader("User");
        for (auto &c : user)
            add(c);
    }
    if (!other.empty())
    {
        juce::PopupMenu sub;
        for (auto &c : other)
            sub.addItem(c, [this, c]() { categoryEd.setText(c, juce::sendNotification); });
        menu.addSubMenu("Factory & Third Party", sub);
    }

    // Drawn inside this panel rather than as a separate native window, which is
    // unreliable on Android
    menu.showMenuAsync(juce::PopupMenu::Options()
                           .withParentComponent(this)
                           .withTargetComponent(&categoryButton)
                           .withMinimumWidth(240)
                           .withStandardItemHeight(40));
}

void PerformanceSaveDialog::save()
{
    auto s = getSynth ? getSynth() : nullptr;
    if (!s)
    {
        setMessage("No synthesizer is available to save", true);
        return;
    }
    auto &storage = s->storage;

    auto name = trimmed(nameEd);
    auto category = trimmed(categoryEd);
    if (category.empty())
        category = "Unsorted";

    if (name.empty())
    {
        setMessage("Please enter a patch name", true);
        nameEd.grabKeyboardFocus();
        return;
    }
    if (!isValidPatchName(name))
    {
        setMessage("Patch names can't contain / \\ : or control characters", true);
        nameEd.grabKeyboardFocus();
        return;
    }
    if (!isValidCategoryPath(category))
    {
        setMessage("Category must be a relative folder name, like Bass or Leads/Mono", true);
        categoryEd.grabKeyboardFocus();
        return;
    }
    if (storage.userPatchesPath.empty())
    {
        setMessage("Your user patch folder is not available. Restart the app and try again.",
                   true);
        return;
    }

    auto target = storage.userPatchesPath / string_to_path(category) / string_to_path(name + ".fxp");
    std::error_code ec;
    if (!confirmOverwrite && fs::exists(target, ec))
    {
        confirmOverwrite = true;
        saveButton.setButtonText("Overwrite");
        setMessage("'" + name + "' already exists in " + category + ". Tap Overwrite to replace it.",
                   true);
        return;
    }

    auto &patch = storage.getPatch();
    const auto oldName = patch.name;
    const auto oldCategory = patch.category;
    const auto oldAuthor = patch.author;
    const auto oldComment = patch.comment;
    const bool oldDawPopulated = patch.dawExtraState.isPopulated;
    const bool oldDirty = patch.isDirty;

    // Keep the old file aside while writing so a failed overwrite cannot destroy it.
    ec.clear();
    const bool existedBefore = fs::exists(target, ec) && !ec;
    fs::path backupPath = target;
    backupPath += ".bak";
    if (existedBefore)
    {
        std::error_code backupEc;
        fs::remove(backupPath, backupEc);
        backupEc.clear();
        fs::rename(target, backupPath, backupEc);
        if (backupEc)
        {
            setMessage("Could not prepare to overwrite the existing patch. Check app storage "
                       "and try again.",
                       true);
            return;
        }
    }

    patch.name = name;
    patch.category = category;
    patch.author = trimmed(authorEd);
    patch.comment = commentEd.getText().toStdString();
    // As in the full save dialog: ignore whatever came from a host
    patch.dawExtraState.isPopulated = false;

    // The overwrite question was already answered above. savePatch() reports errors through
    // the editor's error listener, which is hidden behind Perform mode, so use its return
    // value and check that the new file landed on disk.
    const bool saved = s->savePatch(/*factoryInPlace=*/false, /*skipOverwrite=*/true);

    std::error_code vec;
    const bool written =
        saved && fs::exists(target, vec) && !vec && fs::file_size(target, vec) > 0 && !vec;
    if (!written)
    {
        std::error_code cleanupEc;
        fs::remove(target, cleanupEc);
        if (existedBefore)
            fs::rename(backupPath, target, cleanupEc);

        patch.name = oldName;
        patch.category = oldCategory;
        patch.author = oldAuthor;
        patch.comment = oldComment;
        patch.dawExtraState.isPopulated = oldDawPopulated;
        patch.isDirty = oldDirty;
        setMessage("Could not save the patch. Check that app storage is writable, then try again.",
                   true);
        return;
    }

    if (existedBefore)
    {
        std::error_code cleanupEc;
        fs::remove(backupPath, cleanupEc);
    }

    s->refresh_editor = true;
    close();
}

void PerformanceSaveDialog::mouseUp(const juce::MouseEvent &e)
{
    // Tapping the dimmed area outside the panel cancels
    if (!panel.contains(e.getPosition()))
        close();
}

bool PerformanceSaveDialog::keyPressed(const juce::KeyPress &k)
{
    if (k == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }
    return false;
}

void PerformanceSaveDialog::paint(juce::Graphics &g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.55f));

    g.setColour(Colours::panel);
    g.fillRoundedRectangle(panel.toFloat(), 10.f);
    g.setColour(Colours::outline);
    g.drawRoundedRectangle(panel.toFloat(), 10.f, 1.f);

    auto r = panel.reduced(padSize);
    auto header = r.removeFromTop(juce::jmin(headerHeight, r.getHeight()));
    auto titleArea = header.withRight(cancelButton.getX() - 8);
    g.setColour(Colours::text);
    g.setFont(perfFont(panel.getWidth() < 520 ? 17.f : 20.f, juce::Font::bold));
    g.drawText("Save Patch", titleArea, juce::Justification::centredLeft, true);

    // Field labels sit in the gap immediately left of each editor. Label widths are
    // recorded during layout so they never overlap the category chooser button.
    g.setFont(perfFont(panel.getWidth() < 520 ? 12.f : 13.f, juce::Font::bold));
    g.setColour(Colours::textDim);
    const juce::TextEditor *eds[] = {&nameEd, &categoryEd, &authorEd, &commentEd};
    for (size_t i = 0; i < labelWidths.size(); ++i)
    {
        auto b = eds[i]->getBounds();
        auto lw = labelWidths[i];
        if (lw <= 0 || b.getHeight() <= 0)
            continue;
        g.drawFittedText(eds[i]->getTextToShowWhenEmpty(),
                         juce::Rectangle<int>(b.getX() - lw, b.getY(), juce::jmax(0, lw - 8),
                                              b.getHeight()),
                         juce::Justification::centredRight, 1);
    }

    auto msg = messageArea.isEmpty() ? panel.reduced(padSize).removeFromBottom(20) : messageArea;
    g.setFont(perfFont(panel.getWidth() < 520 ? 12.f : 13.f));
    g.setColour(messageIsError ? Colours::accent : Colours::textDim);
    g.drawFittedText(message, msg, juce::Justification::centredLeft, 1);
}

void PerformanceSaveDialog::resized()
{
    auto b = getLocalBounds();
    const int margin = 8;
    const int availW = juce::jmax(1, b.getWidth() - 2 * margin);
    const int availH = juce::jmax(1, b.getHeight() - 2 * margin);
    const int w = juce::jmin(920, availW);

    // Keep the panel at the top of the screen because the Android soft keyboard covers
    // the bottom half in landscape. Compact the rows when the IME shrinks the window.
    padSize = 10;
    headerHeight = 40;
    rowHeight = 40;
    int gapV = 8;
    int messageH = 18;
    auto totalH = [this, gapV, messageH]() {
        return padSize * 2 + headerHeight + gapV + rowHeight + gapV + rowHeight + gapV +
               messageH;
    };
    if (totalH() > availH)
    {
        padSize = 6;
        headerHeight = 32;
        rowHeight = 32;
        gapV = 4;
        messageH = 16;
        if (totalH() > availH)
            rowHeight = juce::jmax(24, rowHeight - (totalH() - availH + 1) / 2);
    }
    const int panelH = juce::jmin(totalH(), availH);
    panel = juce::Rectangle<int>(0, 0, w, panelH).withCentre({b.getCentreX(), 0});
    panel.setY(margin);

    auto r = panel.reduced(padSize);
    auto header = r.removeFromTop(juce::jmin(headerHeight, r.getHeight()));
    const int saveW = juce::jlimit(84, 128, header.getWidth() / 5);
    const int cancelW = juce::jlimit(72, 108, header.getWidth() / 6);
    saveButton.setBounds(header.removeFromRight(saveW));
    if (header.getWidth() > 0)
        header.removeFromRight(6);
    cancelButton.setBounds(header.removeFromRight(cancelW));
    if (r.getHeight() > 0)
        r.removeFromTop(gapV);

    fieldLabelWidth = w >= 620 ? 74 : (w >= 460 ? 62 : 52);
    labelWidths = {fieldLabelWidth, fieldLabelWidth, fieldLabelWidth, fieldLabelWidth};
    auto layoutRow = [this](juce::Rectangle<int> row, juce::Component &left,
                            juce::Component &right, juce::Component *extra, int leftIdx,
                            int rightIdx) {
        int half = juce::jmax(0, (row.getWidth() - 12) / 2);
        auto l = row.removeFromLeft(half);
        if (row.getWidth() > 0)
            row.removeFromLeft(12);

        int extraW = 0;
        if (extra)
        {
            extraW = juce::jmin(row.getHeight(), juce::jmax(28, half / 6));
            extraW = juce::jmin(extraW, juce::jmax(0, half - 56));
        }
        int leftLabelW = juce::jmax(0, juce::jmin(fieldLabelWidth, juce::jmax(0, half / 2 - 6)));
        int rightBudget = juce::jmax(0, half - extraW - (extra ? 4 : 0));
        int rightLabelW =
            juce::jmax(0, juce::jmin(fieldLabelWidth, juce::jmax(0, rightBudget / 2 - 6)));
        labelWidths[(size_t)leftIdx] = leftLabelW;
        labelWidths[(size_t)rightIdx] = rightLabelW;

        l.removeFromLeft(leftLabelW);
        left.setBounds(l);
        row.removeFromLeft(rightLabelW);
        if (extra)
        {
            extra->setBounds(row.removeFromRight(extraW));
            if (row.getWidth() > 0)
                row.removeFromRight(4);
        }
        right.setBounds(row);
    };

    auto row1 = r.removeFromTop(juce::jmin(rowHeight, r.getHeight()));
    layoutRow(row1, nameEd, categoryEd, &categoryButton, 0, 1);
    if (r.getHeight() > 0)
        r.removeFromTop(gapV);
    auto row2 = r.removeFromTop(juce::jmin(rowHeight, r.getHeight()));
    layoutRow(row2, authorEd, commentEd, nullptr, 2, 3);
    if (r.getHeight() > 0)
        r.removeFromTop(gapV);
    messageArea = r.removeFromTop(juce::jmin(messageH, r.getHeight()));
}

} // namespace Mobile
} // namespace Surge
