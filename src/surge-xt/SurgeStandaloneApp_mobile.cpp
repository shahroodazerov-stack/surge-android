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
 */

#include <juce_core/system/juce_TargetPlatform.h>
#include <juce_audio_plugin_client/detail/juce_CheckSettingMacros.h>
#include <juce_audio_plugin_client/detail/juce_IncludeSystemHeaders.h>
#include <juce_audio_plugin_client/detail/juce_IncludeModuleHeaders.h>
#include <juce_gui_basics/native/juce_WindowsHooks_windows.h>
#include <juce_audio_plugin_client/detail/juce_PluginUtilities.h>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include <array>
#include <cmath>
#include <cstdlib>
#include <utility>

#ifdef Component
#undef Component
#endif

#ifdef Point
#undef Point
#endif

#include "SurgeSynthEditor.h"
#include "gui/RuntimeFont.h"
#include "gui/SurgeGUIEditor.h"
#include "gui/mobile/PerformanceView.h"
#include "gui/mobile/HelpOverlay.h"
#include "gui/mobile/PerformanceColours.h"
#include "gui/mobile/TouchKeyboard.h"

namespace Surge
{
namespace Standalone
{
namespace iOS
{
#if JUCE_ANDROID
namespace
{
constexpr const char *androidSurgeDataAssetPrefix = "assets/SurgeXTData/";
constexpr const char *androidAssetStampFile = "surge-xt-assets-version.txt";

juce::File getAndroidAppFilesDirectory()
{
    if (auto *home = std::getenv("HOME"); home != nullptr && home[0] != 0)
        return juce::File(home);

    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("files");
}

juce::String readZipEntryText(juce::ZipFile &zip, const juce::String &entryName)
{
    if (auto *entry = zip.getEntry(entryName, true); entry != nullptr)
    {
        if (auto stream = std::unique_ptr<juce::InputStream>(zip.createStreamForEntry(*entry)))
            return stream->readEntireStreamAsString().trim();
    }

    return {};
}

void extractBundledSurgeDataIfNeeded()
{
    auto apkFile = juce::File::getSpecialLocation(juce::File::invokedExecutableFile);
    juce::ZipFile apk(apkFile);

    auto dataPath = getAndroidAppFilesDirectory().getChildFile("SurgeXTData");
    auto stampFile = dataPath.getChildFile(androidAssetStampFile);
    auto bundledStamp =
        readZipEntryText(apk, juce::String(androidSurgeDataAssetPrefix) + androidAssetStampFile);
    auto installedStamp = stampFile.existsAsFile() ? stampFile.loadFileAsString().trim()
                                                   : juce::String{};
    auto hasFactoryData = dataPath.getChildFile("patches_factory").isDirectory();

    if (bundledStamp.isNotEmpty())
    {
        if (installedStamp == bundledStamp && hasFactoryData)
            return;
    }
    else if (hasFactoryData)
    {
        return;
    }

    if (dataPath.exists())
        dataPath.deleteRecursively();

    dataPath.createDirectory();

    for (int i = 0; i < apk.getNumEntries(); ++i)
    {
        auto *entry = apk.getEntry(i);
        if (entry == nullptr || !entry->filename.startsWith(androidSurgeDataAssetPrefix))
            continue;

        auto relativePath =
            entry->filename.fromFirstOccurrenceOf(androidSurgeDataAssetPrefix, false, false);
        if (relativePath.isEmpty() || relativePath.startsWithChar('/') ||
            relativePath.contains(".."))
            continue;

        auto targetFile = dataPath.getChildFile(relativePath);
        if (entry->filename.endsWithChar('/'))
        {
            targetFile.createDirectory();
            continue;
        }

        targetFile.getParentDirectory().createDirectory();
        if (auto inStream = std::unique_ptr<juce::InputStream>(apk.createStreamForEntry(*entry)))
        {
            juce::FileOutputStream outStream(targetFile);
            if (outStream.openedOk())
            {
                outStream.writeFromInputStream(*inStream, -1);
                outStream.flush();
            }
        }
    }

    if (bundledStamp.isNotEmpty())
        stampFile.replaceWithText(bundledStamp + "\n");
}
} // namespace
#endif

void disableFeedbackLoopMute(juce::StandalonePluginHolder &holder)
{
    holder.processorHasPotentialFeedbackLoop = false;
    holder.muteInput = false;
    holder.getMuteInputValue().setValue(false);
}

class PluginHolder final : public juce::StandalonePluginHolder
{
  public:
    using juce::StandalonePluginHolder::StandalonePluginHolder;

    void createPlugin() override
    {
        juce::StandalonePluginHolder::createPlugin();
        disableFeedbackLoopMute(*this);
    }
};

namespace
{
/*
 * The full editor toolbar uses Surge's embedded Lato face instead of JUCE's default font
 * lookup, which can fail on Android, and paints dark buttons that match the Surge XT skin.
 */
class ToolbarLookAndFeel final : public juce::LookAndFeel_V4
{
  public:
    void setFontHeight(float height) { fontHeight = height; }

    juce::Font getTextButtonFont(juce::TextButton &, int) override
    {
        return Surge::Mobile::perfFont(fontHeight, juce::Font::bold);
    }

    void drawButtonBackground(juce::Graphics &g, juce::Button &button,
                              const juce::Colour &backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
        auto fill = backgroundColour;

        if (shouldDrawButtonAsDown)
            fill = fill.brighter(0.18f);
        else if (shouldDrawButtonAsHighlighted)
            fill = fill.brighter(0.08f);

        g.setColour(fill.withMultipliedAlpha(button.isEnabled() ? 1.f : 0.5f));
        g.fillRoundedRectangle(bounds, 6.f);

        g.setColour(button.getToggleState() ? Surge::Mobile::Colours::accent
                                            : Surge::Mobile::Colours::outline);
        g.drawRoundedRectangle(bounds, 6.f, button.getToggleState() ? 1.6f : 1.f);
    }

    void drawButtonText(juce::Graphics &g, juce::TextButton &button, bool, bool) override
    {
        g.setFont(getTextButtonFont(button, button.getHeight()));
        g.setColour(button
                        .findColour(button.getToggleState() ? juce::TextButton::textColourOnId
                                                            : juce::TextButton::textColourOffId)
                        .withMultipliedAlpha(button.isEnabled() ? 1.f : 0.5f));
        g.drawFittedText(button.getButtonText(), button.getLocalBounds().reduced(3, 0),
                         juce::Justification::centred, 1, 0.8f);
    }

  private:
    float fontHeight{14.f};
};
} // namespace

#if JUCE_ANDROID
class AndroidAudioDeviceSettingsComponent final : public juce::Component,
                                                  private juce::ChangeListener
{
  public:
    AndroidAudioDeviceSettingsComponent(juce::AudioDeviceManager &deviceManagerToUse,
                                        bool showMidiOutputSelector)
        : deviceManager(deviceManagerToUse),
          midiSelector(deviceManagerToUse, 0, 0, 0, 0, true, showMidiOutputSelector, true, false)
    {
        deviceLabel.setText("Device:", juce::dontSendNotification);
        sampleRateLabel.setText("Sample rate:", juce::dontSendNotification);
        bufferSizeLabel.setText("Audio buffer size:", juce::dontSendNotification);

        addAndMakeVisible(deviceLabel);
        addAndMakeVisible(deviceName);
        addAndMakeVisible(sampleRateLabel);
        addAndMakeVisible(sampleRateDropDown);
        addAndMakeVisible(bufferSizeLabel);
        addAndMakeVisible(bufferSizeDropDown);
        addAndMakeVisible(midiSelector);

        sampleRateDropDown.onChange = [this]() { applySampleRate(); };
        bufferSizeDropDown.onChange = [this]() { applyBufferSize(); };

        deviceManager.addChangeListener(this);
        refresh();
    }

    ~AndroidAudioDeviceSettingsComponent() override { deviceManager.removeChangeListener(this); }

    int getItemHeight() const { return itemHeight; }

    int getRecommendedHeight() const
    {
        return topPadding + (itemHeight + rowGap) * 3 + sectionGap + midiSelector.getHeight() +
               bottomPadding;
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(horizontalPadding, topPadding);

        layoutRow(r, deviceLabel, deviceName);
        r.removeFromTop(rowGap);

        layoutRow(r, sampleRateLabel, sampleRateDropDown);
        r.removeFromTop(rowGap);

        layoutRow(r, bufferSizeLabel, bufferSizeDropDown);
        r.removeFromTop(sectionGap);

        midiSelector.setBounds(r.withHeight(midiSelector.getHeight()));
    }

    void childBoundsChanged(juce::Component *childComp) override
    {
        // AudioDeviceSelectorComponent recalculates its height from its current width when
        // it is resized. Keep this container tall enough for the viewport to scroll to all
        // of its MIDI controls.
        if (childComp == &midiSelector)
        {
            const int recommended = getRecommendedHeight();
            if (recommended != getHeight())
                setSize(getWidth(), recommended);
        }
    }

  private:
    static constexpr int itemHeight = 24;
    static constexpr int horizontalPadding = 8;
    static constexpr int topPadding = 8;
    static constexpr int bottomPadding = 8;
    static constexpr int labelWidth = 130;
    static constexpr int rowGap = 8;
    static constexpr int sectionGap = 14;

    juce::AudioDeviceManager &deviceManager;
    juce::Label deviceLabel;
    juce::Label deviceName;
    juce::Label sampleRateLabel;
    juce::ComboBox sampleRateDropDown;
    juce::Label bufferSizeLabel;
    juce::ComboBox bufferSizeDropDown;
    juce::AudioDeviceSelectorComponent midiSelector;
    juce::ScopedMessageBox messageBox;
    bool isRefreshing = false;

    void layoutRow(juce::Rectangle<int> &r, juce::Component &label, juce::Component &control)
    {
        auto row = r.removeFromTop(itemHeight);
        label.setBounds(row.removeFromLeft(labelWidth));
        row.removeFromLeft(8);
        control.setBounds(row);
    }

    void changeListenerCallback(juce::ChangeBroadcaster *) override { refresh(); }

    void refresh()
    {
        const juce::ScopedValueSetter<bool> scope(isRefreshing, true);

        auto *device = deviceManager.getCurrentAudioDevice();
        const auto hasDevice = device != nullptr;

        deviceName.setText(hasDevice ? device->getTypeName() + " - " + device->getName()
                                     : juce::String("No audio device"),
                           juce::dontSendNotification);

        sampleRateDropDown.setEnabled(hasDevice);
        bufferSizeDropDown.setEnabled(hasDevice);
        sampleRateDropDown.clear(juce::dontSendNotification);
        bufferSizeDropDown.clear(juce::dontSendNotification);

        if (device == nullptr)
        {
            setSize(getWidth(), getRecommendedHeight());
            return;
        }

        auto currentRate = device->getCurrentSampleRate();
        if (juce::approximatelyEqual(currentRate, 0.0))
            currentRate = 48000.0;

        auto rates = device->getAvailableSampleRates();
        rates.sort();

        for (auto rate : rates)
        {
            const auto intRate = juce::roundToInt(rate);
            if (intRate > 0)
                sampleRateDropDown.addItem(getSampleRateText(intRate), intRate);
        }

        const auto intCurrentRate = juce::roundToInt(currentRate);
        if (sampleRateDropDown.indexOfItemId(intCurrentRate) >= 0)
            sampleRateDropDown.setSelectedId(intCurrentRate, juce::dontSendNotification);
        else
            sampleRateDropDown.setText(getSampleRateText(intCurrentRate), juce::dontSendNotification);

        auto bufferSizes = getConservativeAndroidBufferSizes(*device, currentRate);
        const auto currentBufferSize = device->getCurrentBufferSizeSamples();

        if (currentBufferSize > 0)
            bufferSizes.addIfNotAlreadyThere(currentBufferSize);

        bufferSizes.sort();

        for (auto bufferSize : bufferSizes)
            bufferSizeDropDown.addItem(getBufferSizeText(bufferSize, currentRate), bufferSize);

        if (bufferSizeDropDown.indexOfItemId(currentBufferSize) >= 0)
            bufferSizeDropDown.setSelectedId(currentBufferSize, juce::dontSendNotification);
        else if (currentBufferSize > 0)
            bufferSizeDropDown.setText(getBufferSizeText(currentBufferSize, currentRate),
                                       juce::dontSendNotification);

        setSize(getWidth(), getRecommendedHeight());
    }

    static juce::Array<int> getConservativeAndroidBufferSizes(juce::AudioIODevice &device,
                                                              double currentRate)
    {
        auto available = device.getAvailableBufferSizes();
        available.sort();

        juce::Array<int> result;
        static constexpr double targetDurationsMs[] = {8.0, 16.0, 24.0, 32.0, 40.0, 80.0};

        for (auto targetDurationMs : targetDurationsMs)
        {
            const auto targetSamples =
                juce::roundToInt(targetDurationMs * currentRate / 1000.0);

            int chosenSize = 0;
            for (auto availableSize : available)
            {
                if (availableSize >= targetSamples)
                {
                    chosenSize = availableSize;
                    break;
                }
            }

            if (chosenSize == 0 && !available.isEmpty())
                chosenSize = available.getLast();

            if (chosenSize > 0)
                result.addIfNotAlreadyThere(chosenSize);
        }

        return result;
    }

    static juce::String getSampleRateText(int rate) { return juce::String(rate) + " Hz"; }

    static juce::String getBufferSizeText(int bufferSize, double currentRate)
    {
        return juce::String(bufferSize) + " samples (" +
               juce::String(bufferSize * 1000.0 / currentRate, 1) + " ms)";
    }

    void applySampleRate()
    {
        if (isRefreshing || sampleRateDropDown.getSelectedId() <= 0)
            return;

        auto config = deviceManager.getAudioDeviceSetup();
        config.sampleRate = sampleRateDropDown.getSelectedId();
        applyConfig(config);
    }

    void applyBufferSize()
    {
        if (isRefreshing || bufferSizeDropDown.getSelectedId() <= 0)
            return;

        auto config = deviceManager.getAudioDeviceSetup();
        config.bufferSize = bufferSizeDropDown.getSelectedId();
        applyConfig(config);
    }

    void applyConfig(const juce::AudioDeviceManager::AudioDeviceSetup &config)
    {
        auto error = deviceManager.setAudioDeviceSetup(config, true);

        if (error.isNotEmpty())
        {
            messageBox = juce::AlertWindow::showScopedAsync(
                juce::MessageBoxOptions()
                    .withIconType(juce::MessageBoxIconType::WarningIcon)
                    .withTitle("Error when trying to open audio device!")
                    .withMessage(error)
                    .withButton("OK"),
                nullptr);
        }

        refresh();
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AndroidAudioDeviceSettingsComponent)
};
#endif

class AudioSettingsComponent final : public juce::Component
{
  public:
    AudioSettingsComponent(juce::StandalonePluginHolder &pluginHolder,
                           juce::AudioDeviceManager &deviceManagerToUse,
                           int maxAudioInputChannels, int maxAudioOutputChannels)
        : owner(pluginHolder),
#if JUCE_ANDROID
          deviceSelector(deviceManagerToUse, pluginHolder.processor.get() != nullptr &&
                                                 pluginHolder.processor->producesMidi()),
#else
          deviceSelector(deviceManagerToUse, 0, maxAudioInputChannels, 0, maxAudioOutputChannels,
                         true,
                         (pluginHolder.processor.get() != nullptr &&
                          pluginHolder.processor->producesMidi()),
                         true, false),
#endif
          shouldMuteLabel("Feedback Loop:", "Feedback Loop:"),
          shouldMuteButton("Mute audio input"), closeButton("Close Settings")
    {
        setOpaque(true);

        shouldMuteButton.setClickingTogglesState(true);
        shouldMuteButton.getToggleStateValue().referTo(owner.shouldMuteInput);

#if JUCE_ANDROID
        selectorViewport.setViewedComponent(&deviceSelector, /*deleteComponentWhenNoLongerNeeded=*/false);
        selectorViewport.setScrollBarsShown(/*vertical=*/true, /*horizontal=*/false);
        selectorViewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all);
        selectorViewport.setScrollBarThickness(10);
        selectorViewport.getVerticalScrollBar().setColour(juce::ScrollBar::thumbColourId,
                                                          Surge::Mobile::Colours::accentDim);
        addAndMakeVisible(selectorViewport);
#else
        addAndMakeVisible(deviceSelector);
#endif
        addAndMakeVisible(closeButton);

        closeButton.onClick = [this]() {
            if (auto *w = findParentComponentOfClass<juce::DialogWindow>())
                w->exitModalState(0);
        };

        if (owner.getProcessorHasPotentialFeedbackLoop())
        {
            addAndMakeVisible(shouldMuteButton);
            addAndMakeVisible(shouldMuteLabel);
            shouldMuteLabel.attachToComponent(&shouldMuteButton, true);
        }
    }

    void paint(juce::Graphics &g) override
    {
        g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
    }

    void resized() override
    {
        const juce::ScopedValueSetter<bool> scope(isResizing, true);

        auto r = getLocalBounds();
        auto bottomArea = r.removeFromBottom(closeAreaHeight);
        closeButton.setBounds(bottomArea.reduced(20, 10));

        if (owner.getProcessorHasPotentialFeedbackLoop())
        {
            auto itemHeight = deviceSelector.getItemHeight();
            auto extra = r.removeFromTop(itemHeight);
            auto separatorHeight = (itemHeight >> 1);

            shouldMuteButton.setBounds(juce::Rectangle<int>(
                extra.proportionOfWidth(0.35f), separatorHeight, extra.proportionOfWidth(0.60f),
                deviceSelector.getItemHeight()));

            r.removeFromTop(separatorHeight);
        }

#if JUCE_ANDROID
        // The Android settings panel is taller than a landscape phone. Keep the close
        // button fixed at the bottom and let the device/MIDI controls scroll above it.
        selectorViewport.setBounds(r);
        int innerWidth = juce::jmax(1, r.getWidth());
        const int innerHeight = deviceSelector.getRecommendedHeight();
        if (innerHeight > r.getHeight())
            innerWidth = juce::jmax(1, innerWidth - selectorViewport.getScrollBarThickness());
        deviceSelector.setSize(innerWidth, innerHeight);
#else
        deviceSelector.setBounds(r);
#endif
    }

    void childBoundsChanged(juce::Component *childComp) override
    {
#if !JUCE_ANDROID
        if (!isResizing && childComp == &deviceSelector)
            setToRecommendedSize();
#else
        juce::ignoreUnused(childComp);
#endif
    }

    void setToRecommendedSize(int maxHeight = 0)
    {
        const auto extraHeight = [this]() {
            if (!owner.getProcessorHasPotentialFeedbackLoop())
                return 0;

            const auto itemHeight = deviceSelector.getItemHeight();
            const auto separatorHeight = (itemHeight >> 1);
            return itemHeight + separatorHeight;
        }();

#if JUCE_ANDROID
        int height = deviceSelector.getRecommendedHeight() + extraHeight + closeAreaHeight;
#else
        int height = deviceSelector.getHeight() + extraHeight + closeAreaHeight;
#endif
        if (maxHeight > 0)
            height = juce::jmin(height, maxHeight);
        height = juce::jmax(height, closeAreaHeight + 120);
        setSize(getWidth(), height);
    }

    ~AudioSettingsComponent() override
    {
        // JUCE only saves the audio setup on a clean shutdown, which mobile apps rarely get,
        // so write it out as soon as the settings are closed.
        owner.saveAudioDeviceState();
        if (auto *props = dynamic_cast<juce::PropertiesFile *>(owner.settings.get()))
            props->saveIfNeeded();
    }

  private:
    static constexpr int closeAreaHeight = 50;

    juce::StandalonePluginHolder &owner;
#if JUCE_ANDROID
    AndroidAudioDeviceSettingsComponent deviceSelector;
    juce::Viewport selectorViewport;
#else
    juce::AudioDeviceSelectorComponent deviceSelector;
#endif
    juce::Label shouldMuteLabel;
    juce::ToggleButton shouldMuteButton;
    juce::TextButton closeButton;
    bool isResizing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AudioSettingsComponent)
};

std::unique_ptr<juce::StandalonePluginHolder>
prepareStandalonePluginHolder(std::unique_ptr<juce::StandalonePluginHolder> holder)
{
    if (holder != nullptr)
        disableFeedbackLoopMute(*holder);

    return holder;
}

class StandaloneWindow final : public juce::StandaloneFilterWindow
{
  public:
    StandaloneWindow(const juce::String &title, juce::Colour backgroundColour,
                     std::unique_ptr<juce::StandalonePluginHolder> pluginHolderIn)
        : juce::StandaloneFilterWindow(title, backgroundColour,
                                       prepareStandalonePluginHolder(std::move(pluginHolderIn))),
          optionsButton("Options"),
          zoomInButton("zoom+"),
          zoomOutButton("zoom-"),
          zoomFitButton("fit"),
          keysButton("keys"),
          performButton("perform"),
          helpButton("?")
    {
        juce::Component::addAndMakeVisible(&optionsButton);
        optionsButton.onClick = [this]() { showAudioSettingsDialog(); };
        optionsButton.setTriggeredOnMouseDown(true);
        optionsButton.setAlwaysOnTop(true);

        juce::Component::addAndMakeVisible(&zoomOutButton);
        zoomOutButton.onClick = [this]() { changeZoom(-10.0f); };
        zoomOutButton.setTriggeredOnMouseDown(true);
        zoomOutButton.setAlwaysOnTop(true);

        juce::Component::addAndMakeVisible(&zoomInButton);
        zoomInButton.onClick = [this]() { changeZoom(10.0f); };
        zoomInButton.setTriggeredOnMouseDown(true);
        zoomInButton.setAlwaysOnTop(true);

        juce::Component::addAndMakeVisible(&zoomFitButton);
        zoomFitButton.onClick = [this]() { fitZoom(); };
        zoomFitButton.setTriggeredOnMouseDown(true);
        zoomFitButton.setAlwaysOnTop(true);

        juce::Component::addAndMakeVisible(&keysButton);
        keysButton.onClick = [this]() { setFullEditorKeyboardOpen(!dockedKeyboardOpen); };
        keysButton.setTriggeredOnMouseDown(true);
        keysButton.setAlwaysOnTop(true);

        juce::Component::addAndMakeVisible(&performButton);
        performButton.onClick = [this]() { setPerformanceMode(true); };
        performButton.setTriggeredOnMouseDown(true);
        performButton.setAlwaysOnTop(true);

        juce::Component::addAndMakeVisible(&helpButton);
        helpButton.onClick = [this]() { showHelpDialog(); };
        helpButton.setTriggeredOnMouseDown(true);
        helpButton.setAlwaysOnTop(true);

        toolbarLookAndFeel.setFontHeight(14.f);
        for (auto *b : getToolbarButtons())
        {
            b->setLookAndFeel(&toolbarLookAndFeel);
            b->setWantsKeyboardFocus(false);
            b->setMouseClickGrabsKeyboardFocus(false);
            b->setColour(juce::TextButton::buttonColourId,
                         Surge::Mobile::Colours::panelRaised);
            b->setColour(juce::TextButton::buttonOnColourId,
                         Surge::Mobile::Colours::accentDim);
            b->setColour(juce::TextButton::textColourOffId, Surge::Mobile::Colours::text);
            b->setColour(juce::TextButton::textColourOnId, Surge::Mobile::Colours::accent);
        }
        keysButton.setClickingTogglesState(false);

        setupDockedKeyboard();
        setupiPhoneScrollIfNeeded();
        setupPerformanceView();
    }

    ~StandaloneWindow() override
    {
        saveScrollPosition();
        for (auto *b : getToolbarButtons())
            b->setLookAndFeel(nullptr);
    }

    void paint(juce::Graphics &g) override
    {
        juce::ResizableWindow::paint(g);

        if (!performanceMode && !toolbarBackground.isEmpty())
        {
            g.setColour(Surge::Mobile::Colours::background);
            g.fillRect(toolbarBackground);
            g.setColour(Surge::Mobile::Colours::outline);
            g.fillRect(toolbarBackground.getX(), toolbarBackground.getBottom() - 1,
                       toolbarBackground.getWidth(), 1);
        }
    }

    void saveScrollPosition()
    {
        if (scrollViewport && pluginHolder && pluginHolder->processor)
        {
            if (auto *ed = dynamic_cast<SurgeSynthEditor *>(pluginHolder->processor->getActiveEditor()))
            {
                if (auto *sge = ed->getSurgeGUIEditor())
                {
                    auto pos = scrollViewport->getViewPosition();
                    Surge::Storage::updateUserDefaultValue(&(sge->synth->storage),
                                                           Surge::Storage::MobileScrollPosition,
                                                           std::make_pair(pos.x, pos.y));
                }
            }
        }
    }

    void saveZoom(float zf)
    {
        if (pluginHolder && pluginHolder->processor)
        {
            if (auto *ed = dynamic_cast<SurgeSynthEditor *>(pluginHolder->processor->getActiveEditor()))
            {
                if (auto *sge = ed->getSurgeGUIEditor())
                {
                    Surge::Storage::updateUserDefaultValue(&(sge->synth->storage),
                                                           Surge::Storage::DefaultZoom,
                                                           (int)std::round(zf));
                }
            }
        }
    }

    void applyZoom(float requestedZoom, bool keepViewCenter)
    {
        auto *ed = getSurgeEditor();
        if (ed == nullptr)
            return;
        auto *sge = ed->getSurgeGUIEditor();
        if (sge == nullptr)
            return;

        const float newZoom = juce::jlimit(25.f, 400.f, std::round(requestedZoom));
        const int oldEditorW = ed->getWidth();
        const int oldEditorH = ed->getHeight();
        double centreX = 0.5;
        double centreY = 0.5;

        if (keepViewCenter && scrollViewport != nullptr && oldEditorW > 0 && oldEditorH > 0 &&
            scrollViewport->getWidth() > 0 && scrollViewport->getHeight() > 0)
        {
            const auto viewPos = scrollViewport->getViewPosition();
            centreX = (viewPos.x + scrollViewport->getWidth() * 0.5 - edgeHorizontalPadding) /
                      static_cast<double>(oldEditorW);
            centreY = (viewPos.y + scrollViewport->getHeight() * 0.5 - edgeVerticalPadding) /
                      static_cast<double>(oldEditorH);
        }

        sge->resizeWindow(newZoom);
        saveZoom(newZoom);
        resized();

        if (scrollViewport != nullptr)
        {
            if (keepViewCenter && ed->getWidth() > 0 && ed->getHeight() > 0)
            {
                const int newX = juce::roundToInt(centreX * ed->getWidth() +
                                                  edgeHorizontalPadding -
                                                  scrollViewport->getWidth() * 0.5);
                const int newY = juce::roundToInt(centreY * ed->getHeight() +
                                                  edgeVerticalPadding -
                                                  scrollViewport->getHeight() * 0.5);
                scrollViewport->setViewPosition(newX, newY);
            }
            else
            {
                scrollViewport->setViewPosition(edgeHorizontalPadding, edgeVerticalPadding);
            }
        }
        saveScrollPosition();
    }

    void changeZoom(float delta)
    {
        if (auto *ed = getSurgeEditor())
            if (auto *sge = ed->getSurgeGUIEditor())
                applyZoom(sge->getZoomFactor() + delta, /*keepViewCenter=*/true);
    }

    // Zoom percentage that fits the whole editor width into the space left after the
    // toolbar, safe-area insets and the docked piano, using the current skin's width.
    float calcFitZoom() const
    {
        int availableWidth = 0;
        if (scrollViewport != nullptr && scrollViewport->getWidth() > 0)
            availableWidth = scrollViewport->getWidth();
        if (availableWidth <= 0)
            availableWidth = editorViewportBounds.getWidth();
        if (availableWidth <= 0)
            availableWidth = getSafeAreaBounds().getWidth();
        if (availableWidth <= 0)
            return 100.f;

        // Leave a few pixels so scrollbar overlays and integer rounding never hide an edge.
        availableWidth = juce::jmax(120, availableWidth - 8);

        int skinWidth = 913;
        if (auto *ed = getSurgeEditor())
            if (auto *sge = ed->getSurgeGUIEditor())
                if (sge->getWindowSizeX() > 0)
                    skinWidth = sge->getWindowSizeX();

        const int fit = static_cast<int>(
            std::floor(static_cast<double>(availableWidth) * 100.0 / skinWidth));
        return static_cast<float>(juce::jlimit(25, 400, fit));
    }

    void fitZoom(bool persist = true)
    {
        auto *ed = getSurgeEditor();
        if (ed == nullptr)
            return;
        auto *sge = ed->getSurgeGUIEditor();
        if (sge == nullptr)
            return;

        const float fit = calcFitZoom();
        sge->resizeWindow(fit);
        if (persist)
            saveZoom(fit);
        resized();
        if (scrollViewport != nullptr)
            scrollViewport->setViewPosition(edgeHorizontalPadding, edgeVerticalPadding);
        if (persist)
            saveScrollPosition();
    }

    SurgeSynthEditor *getSurgeEditor() const
    {
        if (pluginHolder && pluginHolder->processor)
            return dynamic_cast<SurgeSynthEditor *>(pluginHolder->processor->getActiveEditor());
        return nullptr;
    }

    // Switches between the full Surge editor and the touch-first Perform view.
    void setPerformanceMode(bool on, bool persist = true)
    {
        if (!performanceView)
            return;

        performanceMode = on;

        for (auto *b : getToolbarButtons())
            b->setVisible(!on);

        if (scrollViewport)
            scrollViewport->setVisible(!on);
        else if (auto *c = getContentComponent())
            c->setVisible(!on);

        if (helpOverlay)
            helpOverlay->setVisible(false);

        performanceView->setVisible(on);
        performanceView->setActive(on);

        if (on)
        {
            dockedKeyboard.releaseAllNotes();
            juce::PopupMenu::dismissAllActiveMenus();
            performanceView->toFront(false);
        }
        else
        {
            saveScrollPosition();
        }

        resized();
        repaint();

        if (persist)
        {
            if (auto *ed = getSurgeEditor())
                if (auto *sge = ed->getSurgeGUIEditor())
                    Surge::Storage::updateUserDefaultValue(&(sge->synth->storage),
                                                           Surge::Storage::MobilePerformanceMode,
                                                           on ? 1 : 0);
        }
    }

    void resized() override
    {
        auto windowArea = getLocalBounds();
        auto safeArea = getSafeAreaBounds();

        // Keep the perform view clear of notches, cutouts and system bars
        if (performanceView)
            performanceView->setBounds(safeArea);

        auto contentArea = safeArea;
        toolbarBackground = {};
        editorViewportBounds = {};

        if (!performanceMode)
        {
            auto toolbarArea = contentArea.removeFromTop(
                juce::jmin(toolbarHeight, juce::jmax(0, contentArea.getHeight())));
            toolbarBackground =
                juce::Rectangle<int>(0, 0, windowArea.getWidth(), toolbarArea.getBottom());
            layoutToolbar(toolbarArea);

            // In the full editor the on-screen piano is docked below the interface instead
            // of floating over it, so the editor viewport shrinks to make room for the keys.
            if (dockedKeyboardOpen && contentArea.getHeight() > 96)
            {
                const int safeH = safeArea.getHeight();
                int desired = juce::roundToInt(static_cast<float>(safeH) * 0.38f);
                desired = juce::jlimit(128, 248, desired);
                const int maxForEditor =
                    juce::jmax(96, safeH - toolbarArea.getHeight() - 128);
                const int keyHeight = juce::jmin(desired, maxForEditor);

                if (contentArea.getHeight() > keyHeight)
                {
                    dockedKeyboard.setBounds(contentArea.removeFromBottom(keyHeight));
                    dockedKeyboard.setVisible(true);
                }
                else
                {
                    dockedKeyboard.setVisible(false);
                }
            }
            else
            {
                dockedKeyboard.setVisible(false);
            }

            editorViewportBounds = contentArea;
            if (scrollViewport != nullptr)
            {
                // Don't call parent resized() — it would resize content to fill the window,
                // collapsing it and breaking the scroll. Instead, just fit the viewport.
                scrollViewport->setBounds(editorViewportBounds);
            }
            else
            {
                juce::StandaloneFilterWindow::resized();
            }
        }
        else
        {
            for (auto *b : getToolbarButtons())
                b->setVisible(false);
            dockedKeyboard.setVisible(false);

            if (scrollViewport != nullptr)
                scrollViewport->setBounds(safeArea);
            else
                juce::StandaloneFilterWindow::resized();
        }

        layoutHelpOverlay();

        if (performanceView && performanceMode)
        {
            performanceView->toFront(false);
            repaint();
            return;
        }

        if (dockedKeyboardOpen && dockedKeyboard.isVisible())
            dockedKeyboard.toFront(false);

        for (auto *b : getToolbarButtons())
        {
            b->setVisible(true);
            b->toFront(false);
        }

        if (helpOverlay && helpOverlay->isVisible())
            helpOverlay->toFront(false);

        repaint();
    }

  private:
    static constexpr int toolbarHeight = 46;

    std::array<juce::TextButton *, 7> getToolbarButtons()
    {
        return {&optionsButton, &zoomOutButton, &zoomInButton, &zoomFitButton,
                &keysButton, &performButton, &helpButton};
    }

    // Usable area of the window after system bars, notches and software keyboards.
    juce::Rectangle<int> getSafeAreaBounds() const
    {
        auto area = getLocalBounds();
        auto &displays = juce::Desktop::getInstance().getDisplays();
        const juce::Displays::Display *display = displays.getDisplayForRect(getScreenBounds());
        if (display == nullptr)
            display = displays.getPrimaryDisplay();

        if (display != nullptr)
        {
            // JUCE reports keyboardInsets as strictly additive to safeAreaInsets (IME
            // insets minus system bars and cutout), so add them instead of taking a max.
            const auto insets = display->safeAreaInsets;
            const auto keyboard = display->keyboardInsets;
            const int top = juce::jmax(0, insets.getTop()) + juce::jmax(0, keyboard.getTop());
            const int left = juce::jmax(0, insets.getLeft()) + juce::jmax(0, keyboard.getLeft());
            const int right = juce::jmax(0, insets.getRight()) + juce::jmax(0, keyboard.getRight());
            const int bottom =
                juce::jmax(0, insets.getBottom()) + juce::jmax(0, keyboard.getBottom());
            area = area.withTrimmedTop(top)
                       .withTrimmedLeft(left)
                       .withTrimmedRight(right)
                       .withTrimmedBottom(bottom);
        }

        return area;
    }

    // Lays out the dedicated toolbar strip. Button widths are measured from the embedded
    // Lato face so labels never clip, and the row falls back to compact labels on narrow
    // split-screen windows.
    void layoutToolbar(juce::Rectangle<int> area)
    {
        if (area.isEmpty())
            return;

        struct Item
        {
            juce::TextButton *button;
            juce::String label;
        };

        std::array<Item, 7> items{{
            {&optionsButton, "Options"},
            {&zoomOutButton, "zoom-"},
            {&zoomInButton, "zoom+"},
            {&zoomFitButton, "fit"},
            {&keysButton, dockedKeyboardOpen ? "Hide keys" : "Keys"},
            {&performButton, "Perform"},
            {&helpButton, "?"},
        }};

        struct Attempt
        {
            float fontHeight;
            int horizontalPadding;
            int minWidth;
            int gap;
            bool compactLabels;
        };

        const Attempt attempts[] = {
            {14.f, 7, 36, 4, false},
            {12.5f, 6, 32, 4, false},
            {12.5f, 5, 28, 3, true},
            {11.f, 4, 24, 3, true},
        };

        const int buttonHeight = juce::jlimit(28, 40, area.getHeight() - 6);
        const int availableWidth = juce::jmax(1, area.getWidth() - 16);
        std::array<int, 7> widths{};
        int gap = 4;
        int totalWidth = 0;
        float chosenFont = 14.f;

        for (const auto &attempt : attempts)
        {
            auto attemptItems = items;
            if (attempt.compactLabels)
            {
                attemptItems[0].label = "Audio";
                attemptItems[1].label = "-";
                attemptItems[2].label = "+";
                attemptItems[3].label = "fit";
                attemptItems[4].label = dockedKeyboardOpen ? "Hide" : "Keys";
                attemptItems[5].label = "Perform";
                attemptItems[6].label = "?";
            }

            const auto font = Surge::Mobile::perfFont(attempt.fontHeight, juce::Font::bold);
            std::array<int, 7> attemptWidths{};
            int total = attempt.gap * (static_cast<int>(attemptItems.size()) - 1);

            for (size_t i = 0; i < attemptItems.size(); ++i)
            {
                const int textWidth =
                    juce::roundToInt(SST_STRING_WIDTH_FLOAT(font, attemptItems[i].label));
                attemptWidths[i] = juce::jmax(
                    attempt.minWidth, textWidth + attempt.horizontalPadding * 2);
                total += attemptWidths[i];
            }

            items = attemptItems;
            widths = attemptWidths;
            gap = attempt.gap;
            totalWidth = total;
            chosenFont = attempt.fontHeight;

            if (total <= availableWidth)
                break;
        }

        // On extreme split-screen widths shrink the whole row proportionally instead of
        // letting any button label get clipped.
        if (totalWidth > availableWidth && totalWidth > 0)
        {
            const double scale = static_cast<double>(availableWidth) / totalWidth;
            totalWidth = gap * (static_cast<int>(widths.size()) - 1);
            for (auto &w : widths)
            {
                w = juce::jmax(1, static_cast<int>(std::floor(w * scale)));
                totalWidth += w;
            }
        }

        int extra = availableWidth - totalWidth;
        if (extra > 0)
        {
            const int n = static_cast<int>(items.size());
            const int addEach = juce::jmin(28, extra / n);
            if (addEach > 0)
            {
                for (auto &w : widths)
                    w += addEach;
                totalWidth += addEach * n;
                extra -= addEach * n;
            }
        }
        if (extra > 0)
        {
            const int gapCount = static_cast<int>(items.size()) - 1;
            const int addGap = juce::jmin(12, extra / gapCount);
            if (addGap > 0)
            {
                gap += addGap;
                totalWidth += addGap * gapCount;
            }
        }

        toolbarLookAndFeel.setFontHeight(chosenFont);
        for (size_t i = 0; i < items.size(); ++i)
            items[i].button->setButtonText(items[i].label);
        keysButton.setToggleState(dockedKeyboardOpen, juce::dontSendNotification);

        int x = area.getX() + juce::jmax(8, (area.getWidth() - totalWidth) / 2);
        const int y = area.getY() + (area.getHeight() - buttonHeight) / 2;
        for (size_t i = 0; i < items.size(); ++i)
        {
            items[i].button->setBounds(x, y, widths[i], buttonHeight);
            x += widths[i] + gap;
        }
    }

    // Wraps the synth content with empty padding so the user can
    // scroll slightly past every edge, making extremity controls easier to tap.
    // Tablets keep only vertical padding; phones also get horizontal padding so every
    // edge of the Surge editor can be scrolled clear of the screen edge.
    struct PaddingWrapper : public juce::Component
    {
        PaddingWrapper(juce::Component *contentToOwn, int hPad, int vPad)
            : child(contentToOwn), horizontalPad(hPad), verticalPad(vPad)
        {
            addAndMakeVisible(*child);
            child->setTopLeftPosition(horizontalPad, verticalPad);
            setSize(child->getWidth() + 2 * horizontalPad, child->getHeight() + 2 * verticalPad);
        }

        // If Surge internally changes its editor size (e.g. user changes zoom),
        // keep the child positioned and resize this wrapper to match.
        void childBoundsChanged(juce::Component *) override
        {
            child->setTopLeftPosition(horizontalPad, verticalPad);
            setSize(child->getWidth() + 2 * horizontalPad, child->getHeight() + 2 * verticalPad);
        }

        std::unique_ptr<juce::Component> child;
        int horizontalPad;
        int verticalPad;
    };

    std::unique_ptr<PaddingWrapper> paddingWrapper;

    std::unique_ptr<Surge::Mobile::PerformanceView> performanceView;
    bool performanceMode{false};

    void setupDockedKeyboard()
    {
        // Large multi-touch piano docked below the full editor, so the complete Surge XT
        // interface is playable out of the box on a phone or tablet without MIDI hardware.
        dockedKeyboard.onNoteOn = [this](int note, float velocity) {
            if (auto *ed = getSurgeEditor())
                ed->processor.midiKeyboardState.noteOn(1, note, velocity);
        };
        dockedKeyboard.onNoteOff = [this](int note) {
            if (auto *ed = getSurgeEditor())
                ed->processor.midiKeyboardState.noteOff(1, note, 0.f);
        };
        dockedKeyboard.onPitchBend = [this](int bend) {
            if (auto *ed = getSurgeEditor())
                ed->processor.midiFromGUI.push(
                    SurgeSynthProcessor::midiR(SurgeSynthProcessor::midiR::PITCHWHEEL, bend));
        };
        dockedKeyboard.onModWheel = [this](int mod) {
            if (auto *ed = getSurgeEditor())
                ed->processor.midiFromGUI.push(
                    SurgeSynthProcessor::midiR(SurgeSynthProcessor::midiR::MODWHEEL, mod));
        };
        dockedKeyboard.onSustain = [this](bool on) {
            if (auto *ed = getSurgeEditor())
                ed->processor.midiFromGUI.push(
                    SurgeSynthProcessor::midiR(SurgeSynthProcessor::midiR::SUSPEDAL,
                                               on ? 127 : 0));
        };
        juce::Component::addChildComponent(dockedKeyboard);
    }

    void setFullEditorKeyboardOpen(bool open, bool persist = true)
    {
        if (!open)
            dockedKeyboard.releaseAllNotes();
        dockedKeyboardOpen = open;
        keysButton.setToggleState(open, juce::dontSendNotification);

        if (persist)
        {
            if (auto *ed = getSurgeEditor())
                if (auto *sge = ed->getSurgeGUIEditor())
                    Surge::Storage::updateUserDefaultValue(&(sge->synth->storage),
                                                           Surge::Storage::MobileKeyboardOpen,
                                                           open ? 1 : 0);
        }

        resized();
    }

    void restoreMobileKeyboardState()
    {
#if JUCE_ANDROID
        constexpr int defaultKeyboardOpen = 1;
#else
        constexpr int defaultKeyboardOpen = 0;
#endif
        bool open = defaultKeyboardOpen != 0;
        if (auto *ed = getSurgeEditor())
            if (auto *sge = ed->getSurgeGUIEditor())
                open = Surge::Storage::getUserDefaultValue(
                           &(sge->synth->storage), Surge::Storage::MobileKeyboardOpen,
                           defaultKeyboardOpen) != 0;
        setFullEditorKeyboardOpen(open, /*persist=*/false);
    }

    void setupPerformanceView()
    {
        performanceView = std::make_unique<Surge::Mobile::PerformanceView>(
            [this]() { return getSurgeEditor(); });
        performanceView->onExitRequested = [this]() { setPerformanceMode(false); };
        performanceView->onOptionsRequested = [this]() { showAudioSettingsDialog(); };
        performanceView->onHelpRequested = [this]() { showHelpDialog(); };
        juce::Component::addChildComponent(performanceView.get());
        resized();
    }

    void restoreSavedPerformanceMode()
    {
        if (auto *ed = getSurgeEditor())
        {
            if (auto *sge = ed->getSurgeGUIEditor())
            {
                // The full Surge XT editor is the main Android interface. Perform mode is an
                // optional touch-friendly view the user can switch to with the perform button.
                bool on = Surge::Storage::getUserDefaultValue(
                              &(sge->synth->storage), Surge::Storage::MobilePerformanceMode,
                              0) != 0;
                if (on)
                    setPerformanceMode(true, /*persist=*/false);
            }
        }
    }

    struct TwoFingerScrollListener : public juce::MouseListener
    {
        StandaloneWindow *owner{nullptr};
        juce::Viewport *viewport{nullptr};
        std::map<int, juce::Point<float>> activeTouches;
        juce::Point<float> lastCentroid;
        bool isTwoFingerScrolling{false};

        TwoFingerScrollListener(StandaloneWindow *w, juce::Viewport *v)
            : owner(w), viewport(v) {}

        ~TwoFingerScrollListener() override { Surge::GUI::setIsMultiTouchScrolling(false); }

        juce::Point<float> computeCentroid() const
        {
            if (activeTouches.empty())
                return {};
            float x = 0.f;
            float y = 0.f;
            for (const auto &[idx, pt] : activeTouches)
            {
                x += pt.x;
                y += pt.y;
            }
            return {x / static_cast<float>(activeTouches.size()),
                    y / static_cast<float>(activeTouches.size())};
        }

        bool wasMultiTouchGesture{false};

        void mouseDown(const juce::MouseEvent &e) override
        {
            auto pos = e.getScreenPosition().toFloat();
            activeTouches[e.source.getIndex()] = pos;

            if (activeTouches.size() >= 2)
            {
                wasMultiTouchGesture = true;
                Surge::GUI::setIsMultiTouchScrolling(true);
                juce::PopupMenu::dismissAllActiveMenus();
                lastCentroid = computeCentroid();
                isTwoFingerScrolling = true;
            }
        }

        void mouseDrag(const juce::MouseEvent &e) override
        {
            auto pos = e.getScreenPosition().toFloat();
            activeTouches[e.source.getIndex()] = pos;

            if (activeTouches.size() >= 2 && viewport != nullptr)
            {
                wasMultiTouchGesture = true;
                Surge::GUI::setIsMultiTouchScrolling(true);
                juce::PopupMenu::dismissAllActiveMenus();
                auto currentCentroid = computeCentroid();
                if (isTwoFingerScrolling)
                {
                    auto delta = currentCentroid - lastCentroid;
                    auto viewPos = viewport->getViewPosition();
                    viewport->setViewPosition(
                        viewPos.x - juce::roundToInt(delta.x),
                        viewPos.y - juce::roundToInt(delta.y));
                }
                lastCentroid = currentCentroid;
                isTwoFingerScrolling = true;
            }
        }

        void mouseUp(const juce::MouseEvent &e) override
        {
            activeTouches.erase(e.source.getIndex());

            if (activeTouches.size() >= 2)
            {
                lastCentroid = computeCentroid();
            }
            else if (activeTouches.empty())
            {
                if (isTwoFingerScrolling && owner)
                    owner->saveScrollPosition();
                isTwoFingerScrolling = false;
                wasMultiTouchGesture = false;
                Surge::GUI::setIsMultiTouchScrolling(false);
            }
        }
    };

    std::unique_ptr<juce::Viewport> scrollViewport;
    std::unique_ptr<TwoFingerScrollListener> smartDragListener;

    void restoreSavedZoomAndPosition(int hPad, int vPad)
    {
        auto *ed = getSurgeEditor();
        if (ed == nullptr)
            return;
        auto *sge = ed->getSurgeGUIEditor();
        if (sge == nullptr)
            return;

        auto *storage = &(sge->synth->storage);
        const int savedZoom = Surge::Storage::getUserDefaultValue(
            storage, Surge::Storage::DefaultZoom, 0);

        if (savedZoom > 0)
        {
            sge->resizeWindow(static_cast<float>(juce::jlimit(25, 400, savedZoom)));
        }
        else
        {
            // First launch: fit the whole editor width into the usable viewport
            // (after the toolbar, safe area and docked piano). Not persisted, so the
            // default keeps adapting to the available screen area.
            sge->resizeWindow(calcFitZoom());
        }

        resized();

        const int sentinel = -1000004;
        const auto savedPos = Surge::Storage::getUserDefaultValue(
            storage, Surge::Storage::MobileScrollPosition,
            std::make_pair(sentinel, sentinel));

        if (scrollViewport != nullptr)
        {
            if (savedPos.first != sentinel && savedPos.second != sentinel)
                scrollViewport->setViewPosition(savedPos.first, savedPos.second);
            else
                scrollViewport->setViewPosition(hPad, vPad);
        }
    }

    void setupiPhoneScrollIfNeeded()
    {
        // Detect phone vs tablet: tablet short edge >= 768 logical pixels.
        auto &displays = juce::Desktop::getInstance().getDisplays();
        auto *primary = displays.getPrimaryDisplay();
        if (primary == nullptr)
            return;

        const auto userArea = SST_JUCE_DISPLAY_USER_AREA(primary);
        const int shortEdge = juce::jmin(userArea.getWidth(), userArea.getHeight());
        const bool isPhone = (shortEdge < 768);
        // Surge's native canvas size (from globals.h BASE_WINDOW_SIZE_X/Y).
        constexpr int surgeNativeW = 913;
        constexpr int surgeNativeH = 569;

        const int screenW = juce::jmax(userArea.getWidth(), userArea.getHeight());
        const int screenH = shortEdge;

        juce::Component *content = getContentComponent();
        if (content == nullptr)
            return;

        int hPad, vPad;

        if (isPhone)
        {
            // Initial content size for phones; the saved zoom or fit is applied async.
            constexpr float initialPhoneZoom = 1.25f;
            constexpr int edgePadding = 50; // logical px of empty space on each side

            const int contentW = juce::roundToInt(surgeNativeW * initialPhoneZoom);
            const int contentH = juce::roundToInt(surgeNativeH * initialPhoneZoom);

            content->setSize(contentW, contentH);

            hPad = edgePadding;
            vPad = edgePadding;
        }
        else
        {
            content->setSize(surgeNativeW, surgeNativeH);
            constexpr int tabletVerticalMargin = 40;
            hPad = 0;
            vPad = tabletVerticalMargin;
        }

        edgeHorizontalPadding = hPad;
        edgeVerticalPadding = vPad;

        // Detach content from the window without deleting it.
        JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE("-Wdeprecated-declarations")
        setContentComponent(nullptr, /*deleteOldOne=*/false, /*resizeToFit=*/false);
        JUCE_END_IGNORE_WARNINGS_GCC_LIKE

        // Wrap the content in a padded container.
        paddingWrapper = std::make_unique<PaddingWrapper>(content, hPad, vPad);

        // Build the viewport.
        scrollViewport = std::make_unique<juce::Viewport>();
        scrollViewport->setViewedComponent(paddingWrapper.get(), /*deleteOnDetach=*/false);
        scrollViewport->setScrollBarsShown(/*vertical=*/true, /*horizontal=*/true);
        // Turn off native drag-to-scroll. We will handle dragging manually with our listener
        // so we can seamlessly ignore drags that start on sliders.
        scrollViewport->setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::never);
        scrollViewport->setSize(screenW, screenH);
        // Scroll the viewport so the top-left of the content (minus padding) is visible.
        scrollViewport->setViewPosition(hPad, vPad);

        // Attach our custom two-finger drag-to-scroll listener
        smartDragListener = std::make_unique<TwoFingerScrollListener>(this, scrollViewport.get());
        paddingWrapper->addMouseListener(smartDragListener.get(), true);

        setContentNonOwned(scrollViewport.get(), false);
        scrollViewport->setBounds(getLocalBounds());

        // Restore saved state asynchronously once the editor is ready. Restore the
        // keyboard first so the zoom fit sees the final editor viewport height.
        juce::Component::SafePointer<StandaloneWindow> safeThis(this);
        juce::MessageManager::callAsync([safeThis, hPad, vPad]() {
            if (auto *window = safeThis.getComponent())
            {
                window->restoreMobileKeyboardState();
                window->restoreSavedZoomAndPosition(hPad, vPad);
                window->restoreSavedPerformanceMode();
            }
        });
    }

    void showAudioSettingsDialog()
    {
        juce::DialogWindow::LaunchOptions options;

        int maxNumInputs = 0;
        int maxNumOutputs = 0;

        if (pluginHolder->channelConfiguration.size() > 0)
        {
            auto &defaultConfig = pluginHolder->channelConfiguration.getReference(0);
            maxNumInputs = juce::jmax(0, static_cast<int>(defaultConfig.numIns));
            maxNumOutputs = juce::jmax(0, static_cast<int>(defaultConfig.numOuts));
        }

        if (auto *bus = pluginHolder->processor->getBus(true, 0))
            maxNumInputs = juce::jmax(0, bus->getDefaultLayout().size());

        if (auto *bus = pluginHolder->processor->getBus(false, 0))
            maxNumOutputs = juce::jmax(0, bus->getDefaultLayout().size());

        const auto safeArea = getSafeAreaBounds();
        const int dialogWidth =
            juce::jlimit(300, 500, juce::jmax(300, safeArea.getWidth() - 24));
        const int maxDialogHeight = juce::jmax(240, safeArea.getHeight() - 64);

        auto content = std::make_unique<AudioSettingsComponent>(
            *pluginHolder, pluginHolder->deviceManager, maxNumInputs, maxNumOutputs);
        content->setSize(dialogWidth, 550);
        content->setToRecommendedSize(maxDialogHeight);

        auto *contentPtr = content.get();
        options.componentToCentreAround = this;
        options.content.setOwned(content.release());
        options.dialogTitle = juce::translate("Audio/MIDI Settings");
        options.dialogBackgroundColour =
            contentPtr->getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId);
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = false;

        options.launchAsync();
    }

    void showHelpDialog()
    {
        if (!helpOverlay)
        {
            using S = Surge::Mobile::HelpOverlay::Section;
            helpOverlay = std::make_unique<Surge::Mobile::HelpOverlay>(
                "Surge XT Mobile Help",
                std::vector<S>{
                    {"Full Surge XT Interface",
                     "Surge XT opens on its complete editor below a dedicated toolbar: every "
                     "oscillator, filter, modulator, effect, wavetable, patch browser and "
                     "settings panel is there. Pan with two fingers, use zoom- / zoom+ or fit "
                     "to zoom, and long-press for context menus. The toolbar and editor stay "
                     "clear of notches, cutouts and system bars."},
                    {"Two-Finger Scroll / Pan",
                     "Swipe anywhere with two fingers to scroll and pan the synthesizer interface."},
                    {"Right-Click / Context Menu",
                     "Long-press (hold still for ~0.75s) on any slider, knob, or button to open its "
                     "context menu."},
                    {"Single-Finger Controls", "Tap or drag controls directly with one finger."},
                    {"Zoom Controls",
                     "Use zoom- and zoom+ to change the zoom, and fit to fit the whole "
                     "interface width into the space above the piano. It always uses the editor "
                     "area, not the raw display size."},
                    {"On-Screen Piano",
                     "Tap Hide keys / Keys in the toolbar to dock or hide a large multi-touch "
                     "piano below the full editor. Tap higher on a key for a softer note and "
                     "lower for a louder one, or slide a finger across the keys to glide. The "
                     "PITCH and MOD strips are touch wheels; PITCH springs back when released. "
                     "Use -/+ next to OCT to move the visible range and HOLD to sustain notes."},
                    {"Perform Mode",
                     "Tap Perform for an optional simplified full-screen view with a patch "
                     "browser, volume, scene, filter, envelope, FX and macro controls and the "
                     "same on-screen piano. Tap the two-arrow button at the top left to return "
                     "to the full editor. If audio crackles, lower Voices in the MISC panel."},
                    {"Perform Mode Patches",
                     "On smaller screens, tap the patch name to open or close the patch browser. "
                     "The dice loads a random patch from the whole library, and the disk button "
                     "saves the patch. In the browser, the filled star jumps to your "
                     "favorites. Loading patches from Perform mode does not ask about unsaved "
                     "changes."},
                });
            helpOverlay->setAlwaysOnTop(true);
            juce::Component::addChildComponent(helpOverlay.get());
        }
        layoutHelpOverlay();
        helpOverlay->show();
    }

    void layoutHelpOverlay()
    {
        if (!helpOverlay)
            return;
        helpOverlay->setBounds(getSafeAreaBounds());
    }

    std::unique_ptr<Surge::Mobile::HelpOverlay> helpOverlay;

    Surge::Mobile::TouchKeyboard dockedKeyboard;
#if JUCE_ANDROID
    bool dockedKeyboardOpen{true};
#else
    bool dockedKeyboardOpen{false};
#endif

    ToolbarLookAndFeel toolbarLookAndFeel;
    juce::Rectangle<int> toolbarBackground;
    juce::Rectangle<int> editorViewportBounds;
    int edgeHorizontalPadding{50};
    int edgeVerticalPadding{50};

    juce::TextButton optionsButton;
    juce::TextButton zoomInButton;
    juce::TextButton zoomOutButton;
    juce::TextButton zoomFitButton;
    juce::TextButton keysButton;
    juce::TextButton performButton;
    juce::TextButton helpButton;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StandaloneWindow)
};

class StandaloneApp final : public juce::JUCEApplication
{
  public:
    StandaloneApp()
    {
        juce::PropertiesFile::Options options;

        options.applicationName = juce::CharPointer_UTF8(JucePlugin_Name);
        options.filenameSuffix = ".settings";
        options.osxLibrarySubFolder = "Application Support";
        options.folderName = "";

        appProperties.setStorageParameters(options);
    }

    const juce::String getApplicationName() override
    {
        return juce::CharPointer_UTF8(JucePlugin_Name);
    }

    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted(const juce::String &) override {}

    StandaloneWindow *createWindow()
    {
        if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
        {
            jassertfalse;
            return nullptr;
        }

        return new StandaloneWindow(
            getApplicationName(),
            juce::LookAndFeel::getDefaultLookAndFeel().findColour(
                juce::ResizableWindow::backgroundColourId),
            createPluginHolder());
    }

    std::unique_ptr<juce::StandalonePluginHolder> createPluginHolder()
    {
        constexpr auto autoOpenMidiDevices =
#if (JUCE_ANDROID || JUCE_IOS) && !JUCE_DONT_AUTO_OPEN_MIDI_DEVICES_ON_MOBILE
            true;
#else
            false;
#endif

#if JUCE_ANDROID
        // Surge XT is a synth on mobile, so avoid requesting microphone permission.
        constexpr juce::StandalonePluginHolder::PluginInOuts channels[]{{0, 2}};
        const juce::Array<juce::StandalonePluginHolder::PluginInOuts> channelConfig(
            channels, juce::numElementsInArray(channels));
#elif defined(JucePlugin_PreferredChannelConfigurations)
        constexpr juce::StandalonePluginHolder::PluginInOuts channels[]{
            JucePlugin_PreferredChannelConfigurations};
        const juce::Array<juce::StandalonePluginHolder::PluginInOuts> channelConfig(
            channels, juce::numElementsInArray(channels));
#else
        const juce::Array<juce::StandalonePluginHolder::PluginInOuts> channelConfig;
#endif

        return std::make_unique<PluginHolder>(
            appProperties.getUserSettings(), false, juce::String{}, nullptr, channelConfig,
            autoOpenMidiDevices);
    }

    void initialise(const juce::String &) override
    {
#if JUCE_ANDROID
        extractBundledSurgeDataIfNeeded();
#endif

        // Lock to landscape on all iOS devices (iPhone and iPad).
        juce::Desktop::getInstance().setOrientationsEnabled(juce::Desktop::rotatedClockwise |
                                                            juce::Desktop::rotatedAntiClockwise);

        // Prevent the screen from sleeping entirely while the app is open
        juce::Desktop::getInstance().setScreenSaverEnabled(false);

        mainWindow.reset(createWindow());

        if (mainWindow != nullptr)
        {
#if JUCE_STANDALONE_FILTER_WINDOW_USE_KIOSK_MODE
            juce::Desktop::getInstance().setKioskModeComponent(mainWindow.get(), false);
#endif

            mainWindow->setVisible(true);
        }
        else
        {
            pluginHolder = prepareStandalonePluginHolder(createPluginHolder());
        }
    }

    // Writes the current patch, audio setup and settings to disk so they come back on the next launch
    void saveState()
    {
        if (mainWindow != nullptr)
            mainWindow->saveScrollPosition();

        for (auto *holder :
             {pluginHolder.get(), mainWindow != nullptr ? mainWindow->pluginHolder.get() : nullptr})
        {
            if (holder != nullptr)
            {
                holder->savePluginState();
                holder->saveAudioDeviceState();
            }
        }

        appProperties.saveIfNeeded();
    }

    // Mobile apps are usually killed in the background without ever being asked to quit,
    // so save whenever the app leaves the foreground.
    void suspended() override { saveState(); }

    void shutdown() override
    {
        saveState();
        pluginHolder = nullptr;
        mainWindow = nullptr;
        appProperties.saveIfNeeded();
    }

    void systemRequestedQuit() override
    {
        saveState();

        if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
        {
            juce::Timer::callAfterDelay(100, []() {
                if (auto *app = juce::JUCEApplicationBase::getInstance())
                    app->systemRequestedQuit();
            });
        }
        else
        {
            quit();
        }
    }

  private:
    juce::ApplicationProperties appProperties;
    std::unique_ptr<StandaloneWindow> mainWindow;
    std::unique_ptr<juce::StandalonePluginHolder> pluginHolder;
};
} // namespace iOS
} // namespace Standalone
} // namespace Surge

//==============================================================================
// Native JNI implementations to satisfy JuceActivity.java without patching JUCE
#if JUCE_ANDROID
#include <jni.h>
extern "C" {
    JNIEXPORT void JNICALL Java_com_rmsl_juce_JuceActivity_appNewIntent(JNIEnv*, jobject, jobject) {
        // Surge does not use push notifications
    }
    
    JNIEXPORT void JNICALL Java_com_rmsl_juce_JuceActivity_appOnResume(JNIEnv*, jobject) {
        // Surge does not use in-app purchases
    }
}
#endif

#if JUCE_ANDROID
extern "C" __attribute__ ((visibility ("default"))) juce::JUCEApplicationBase* juce_CreateApplication()
{
    return new Surge::Standalone::iOS::StandaloneApp();
}
#else
START_JUCE_APPLICATION(Surge::Standalone::iOS::StandaloneApp)
#endif

#if JucePlugin_Build_Standalone && (JUCE_IOS || JUCE_ANDROID)

JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE("-Wmissing-prototypes")

bool JUCE_CALLTYPE juce_isInterAppAudioConnected()
{
    if (auto *holder = juce::StandalonePluginHolder::getInstance())
        return holder->isInterAppAudioConnected();

    return false;
}

void JUCE_CALLTYPE juce_switchToHostApplication()
{
    if (auto *holder = juce::StandalonePluginHolder::getInstance())
        holder->switchToHostApplication();
}

juce::Image JUCE_CALLTYPE juce_getIAAHostIcon(int size)
{
    if (auto *holder = juce::StandalonePluginHolder::getInstance())
        return holder->getIAAHostIcon(size);

    return {};
}

JUCE_END_IGNORE_WARNINGS_GCC_LIKE

#endif
