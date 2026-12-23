#include <juce_core/system/juce_TargetPlatform.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "plugin/PluginProcessor.h"
#include "OpenPickupAssetsBinaryData.h"

namespace openpickup {

namespace {

juce::String formatActiveAudioDeviceSummary(juce::StandalonePluginHolder* holder) {
    if (holder == nullptr) {
        return "Audio Not Initialized";
    }
    auto& dm = holder->deviceManager;
    const auto typeName = dm.getCurrentAudioDeviceType();
    auto* dev = dm.getCurrentAudioDevice();
    if (dev == nullptr) {
        return (typeName.isNotEmpty() ? typeName : juce::String("No Audio Device")) +
               "  |  Click 'AUDIO / ASIO' to select your interface";
    }
    const double sr = dev->getCurrentSampleRate();
    const int buf = dev->getCurrentBufferSizeSamples();
    const double bufMs = (sr > 0.0) ? (1000.0 * static_cast<double>(buf) / sr) : 0.0;
    const bool muted = holder->getMuteInputValue().getValue();
    return typeName + ": " + dev->getName()
         + juce::String::formatted("  |  %.1f kHz  |  %d smp (%.1f ms)", sr * 0.001, buf, bufMs)
         + (muted ? "  [INPUT MUTED]" : "");
}

void wireStandaloneBridge(juce::StandalonePluginHolder* holder) {
    if (holder == nullptr) {
        return;
    }

    // Prefer native ASIO automatically on Windows when an ASIO driver is installed
    // and the user has not yet saved a different audio setup.
    auto& dm = holder->deviceManager;
    const auto savedState = holder->settings ? holder->settings->getXmlValue("audioSetup") : nullptr;
    if (savedState == nullptr) {
        for (auto* type : dm.getAvailableDeviceTypes()) {
            if (type != nullptr && type->getTypeName().equalsIgnoreCase("ASIO")) {
                type->scanForDevices();
                if (!type->getDeviceNames().isEmpty()) {
                    dm.setCurrentAudioDeviceType("ASIO", true);
                    // Dedicated ASIO guitar interfaces do not cause laptop mic feedback
                    holder->getMuteInputValue().setValue(false);
                    break;
                }
            }
        }
    } else if (dm.getCurrentAudioDeviceType().equalsIgnoreCase("ASIO")) {
        holder->getMuteInputValue().setValue(false);
    }

    if (auto* proc = dynamic_cast<OpenPickupAudioProcessor*>(holder->processor.get())) {
        proc->setStandaloneAudioCallbacks(
            [holder]() {
                if (holder != nullptr) {
                    holder->showAudioSettingsDialog();
                }
            },
            [holder]() -> juce::String {
                return formatActiveAudioDeviceSummary(holder);
            });
    }
}

} // namespace

class OpenPickupStandaloneApp final : public juce::JUCEApplication {
public:
    OpenPickupStandaloneApp() {
        juce::PropertiesFile::Options options;
        options.applicationName = juce::CharPointer_UTF8(JucePlugin_Name);
        options.filenameSuffix = ".settings";
        options.osxLibrarySubFolder = "Application Support";
       #if JUCE_LINUX || JUCE_BSD
        options.folderName = "~/.config";
       #else
        options.folderName = "";
       #endif
        appProperties_.setStorageParameters(options);
    }

    const juce::String getApplicationName() override { return juce::CharPointer_UTF8(JucePlugin_Name); }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted(const juce::String&) override {}

    void initialise(const juce::String&) override {
        auto holder = std::make_unique<juce::StandalonePluginHolder>(
            appProperties_.getUserSettings(),
            false,
            juce::String{},
            nullptr,
            juce::Array<juce::StandalonePluginHolder::PluginInOuts>(),
            false);

        wireStandaloneBridge(holder.get());

        // Automatically unmute input whenever the user selects an ASIO interface
        deviceListener_ = std::make_unique<AsioAutoUnmuteListener>(holder.get());
        holder->deviceManager.addChangeListener(deviceListener_.get());

        mainWindow_ = std::make_unique<juce::StandaloneFilterWindow>(
            getApplicationName(),
            juce::Colour(0xff0b0e12),
            std::move(holder));

        const auto appIcon = juce::ImageCache::getFromMemory(
            openpickup_assets::openpickup_app_icon_png,
            openpickup_assets::openpickup_app_icon_pngSize);
        if (appIcon.isValid()) {
            mainWindow_->setIcon(appIcon);
        }

        mainWindow_->setVisible(true);
    }

    void shutdown() override {
        if (mainWindow_ != nullptr && mainWindow_->pluginHolder != nullptr && deviceListener_ != nullptr) {
            mainWindow_->pluginHolder->deviceManager.removeChangeListener(deviceListener_.get());
        }
        deviceListener_.reset();
        mainWindow_.reset();
        appProperties_.saveIfNeeded();
    }

    void systemRequestedQuit() override {
        if (mainWindow_ != nullptr && mainWindow_->pluginHolder != nullptr) {
            mainWindow_->pluginHolder->savePluginState();
        }
        quit();
    }

private:
    class AsioAutoUnmuteListener final : public juce::ChangeListener {
    public:
        explicit AsioAutoUnmuteListener(juce::StandalonePluginHolder* h) : holder_(h) {}
        void changeListenerCallback(juce::ChangeBroadcaster*) override {
            if (holder_ != nullptr && holder_->deviceManager.getCurrentAudioDeviceType().equalsIgnoreCase("ASIO")) {
                holder_->getMuteInputValue().setValue(false);
            }
        }
    private:
        juce::StandalonePluginHolder* holder_ = nullptr;
    };

    juce::ApplicationProperties appProperties_;
    std::unique_ptr<juce::StandaloneFilterWindow> mainWindow_;
    std::unique_ptr<AsioAutoUnmuteListener> deviceListener_;
};

} // namespace openpickup

JUCE_CREATE_APPLICATION_DEFINE(openpickup::OpenPickupStandaloneApp)
