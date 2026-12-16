#include "PluginEditor.h"
#include "BinaryData.h"

#include <algorithm>
#include "FactoryPresets.h"

namespace
{
constexpr auto initName = "Init / Clean";

bool isFactoryPresetName (const juce::String& name)
{
    return name.equalsIgnoreCase (initName)
        || std::any_of (std::begin (Factory::presets), std::end (Factory::presets),
                        [&] (const auto& preset) { return name.equalsIgnoreCase (preset.name); });
}
}

TapeStop9000Editor::TapeStop9000Editor (TapeStop9000Processor& p)
    : juce::AudioProcessorEditor (p), proc_ (p)
{
    setLookAndFeel (&lf_);
    proc_.takeMeterPeaks();
    proc_.setDisplayEnabled (true);
    // Keep the illustrated, damaged performance-panel identity at its native
    // 3:2 composition; controls are drawn/scaled on top of its physical bays.
    setSize (1200, 800);
    setResizable (true, true);
    setResizeLimits (900, 600, 1920, 1280);
    if (auto* editorConstrainer = getConstrainer())
        editorConstrainer->setFixedAspectRatio (3.0 / 2.0);

    timeKnob_.setValueSuffix ("SEC");
    timeKnob_.setReadoutInTitle();
    const bool syncOn = proc_.getState().getRawParameterValue (P::kSync)->load() > 0.5f;
    timeKnob_.setSynced (syncOn);
    syncDivBox_.setEnabled (syncOn);
    syncDivBox_.setAlpha (syncOn ? 1.f : .55f);
    mix_.setShowTitle (false);
    syncBtn_.setClickingTogglesState (true);
    syncBtn_.setColour (juce::TextButton::buttonColourId, Theme::cyan.darker (.65f));
    syncBtn_.setColour (juce::TextButton::buttonOnColourId, Theme::cyan);
    syncBtn_.setColour (juce::TextButton::textColourOffId, Theme::textDim);
    syncBtn_.setColour (juce::TextButton::textColourOnId, Theme::cyan);
    syncDivBox_.setColour (juce::ComboBox::arrowColourId, Theme::cyan);
    for (auto* button : { &saveBtn_, &saveAsBtn_, &deleteBtn_ })
    {
        button->setColour (juce::TextButton::buttonColourId, Theme::pink);
        button->setColour (juce::TextButton::textColourOffId, Theme::textBright);
    }
    deleteBtn_.setColour (juce::TextButton::textColourOffId, Theme::pink.brighter (.18f));

    modeList_.setTooltip ("Change the motor mode. Shift-click to also load its START and STOP curves.");
    syncBtn_.setTooltip ("Sync the STOP time to the host tempo");
    syncDivBox_.setTooltip ("STOP time division while SYNC is on");
    timeKnob_.getSlider().setTooltip ("STOP time in seconds when SYNC is off");
    kill_.setTooltip ("Toggle STOP / release to run the START curve");
    reverseSwitch_.setTooltip ("Hold SLIP REV for temporary reverse. FWD and REV latch.");
    beatLoops_.setTooltip ("Arm a beat loop; press the active pad again to release");

    auto styleKnob = [this] (KnobBlock& k)
    {
        lf_.setAccentForSlider (&k.getSlider(), k.getAccent());
    };
    for (auto* kb : { &timeKnob_, &inertiaKnob_, &frictionKnob_, &torqueKnob_,
                       &wow_, &flutter_, &noise_, &saturate_,
                       &wobble_, &dropouts_, &pitchDrift_,
                       &mix_ })
        styleKnob (*kb);

    // ---- Add children ----
    signature_ = juce::Drawable::createFromImageData (BinaryData::peppy_svg, BinaryData::peppy_svgSize);
    addAndMakeVisible (banner_);
    addAndMakeVisible (kill_);
    addAndMakeVisible (timeKnob_);
    addAndMakeVisible (inertiaKnob_);
    addAndMakeVisible (frictionKnob_);
    addAndMakeVisible (torqueKnob_);
    addAndMakeVisible (syncBtn_);
    addAndMakeVisible (syncDivBox_);
    addAndMakeVisible (modeList_);
    addAndMakeVisible (qualityList_);
    addAndMakeVisible (startCurve_);
    addAndMakeVisible (stopCurve_);
    addAndMakeVisible (wow_);
    addAndMakeVisible (flutter_);
    addAndMakeVisible (noise_);
    addAndMakeVisible (saturate_);
    addAndMakeVisible (wobble_);
    addAndMakeVisible (dropouts_);
    addAndMakeVisible (pitchDrift_);
    addAndMakeVisible (reverseSwitch_);
    addAndMakeVisible (beatLoops_);
    addAndMakeVisible (mix_);
    addAndMakeVisible (inMeter_);
    addAndMakeVisible (outMeter_);
    addAndMakeVisible (liveScope_);
    addAndMakeVisible (presetBox_);
    addAndMakeVisible (saveBtn_);
    addAndMakeVisible (saveAsBtn_);
    addAndMakeVisible (deleteBtn_);

    // ---- ComboBoxes ----
    {
        auto items = P::syncDivNames();
        for (int i = 0; i < items.size(); ++i)
            syncDivBox_.addItem (items[i], i + 1);
    }
    presetBox_.setTooltip ("Choose a factory bank or saved preset. Live Loops start capture on selection.");
    presetBox_.setTextWhenNothingSelected ("PRESET");
    presetBox_.onChange = [this]() { loadPresetFromCombo(); };

    refreshPresetList();
    const auto factoryName = proc_.getState().state.getProperty ("factoryName").toString();
    if (factoryName.isNotEmpty()) selectPresetByName (factoryName);

    // ---- APVTS attachments ----
    auto& s = proc_.getState();
    auto attachSlider = [this, &s] (juce::Slider& sl, const char* id)
    {
        sliderAttach_.push_back (std::make_unique<SliderAttach> (s, id, sl));
    };
    auto attachButton = [this, &s] (juce::Button& b, const char* id)
    {
        buttonAttach_.push_back (std::make_unique<ButtonAttach> (s, id, b));
    };
    auto attachChoice = [this, &s] (juce::ComboBox& c, const char* id)
    {
        choiceAttach_.push_back (std::make_unique<ChoiceAttach> (s, id, c));
    };

    // The Time knob has a real range, not 0..1. Pull it from APVTS so range is correct.
    timeKnob_.getSlider().setRange (0.05, 30.0, 0.01);

    // ───────────────────────────────────────────────────────────────────
    // PARAMETER ↔ WIDGET ↔ DSP AUDIT  (state-of-the-plugin reference)
    //   ✅ kTime, kInertia, kFriction, kTorque, kWow, kFlutter, kNoise,
    //      kSaturate, kWobble, kDropouts, kPitchDrift, kMix,
    //      kSync, kSyncDiv, kKill, kMode, kQuality, kDirection,
    //      kLoopActive, kLoopLen  →  WIDGET ✓  DSP read ✓
    //   ⚙ kRandom    → hidden GUI (default 0 → no effect)   DSP read ✓
    //   ⚙ kInput     → hidden GUI (default 0 dB → unity)    DSP read ✓
    //   ⚙ kOutput    → hidden GUI (default 0 dB → unity)    DSP read ✓
    //   ⚙ kRebound   → hidden GUI (no painted slot)          DSP read ✓
    //   ⚙ kStartTrigger → host-automatable rising-edge START trigger; there
    //      is intentionally no duplicate manual UI because releasing KILL
    //      already begins the START curve internally.
    // ───────────────────────────────────────────────────────────────────
    attachSlider (timeKnob_.getSlider(),     P::kTime);
    attachSlider (inertiaKnob_.getSlider(),  P::kInertia);
    attachSlider (frictionKnob_.getSlider(), P::kFriction);
    attachSlider (torqueKnob_.getSlider(),   P::kTorque);
    attachSlider (wow_.getSlider(),          P::kWow);
    attachSlider (flutter_.getSlider(),      P::kFlutter);
    attachSlider (noise_.getSlider(),        P::kNoise);
    attachSlider (saturate_.getSlider(),     P::kSaturate);
    attachSlider (wobble_.getSlider(),       P::kWobble);
    attachSlider (dropouts_.getSlider(),     P::kDropouts);
    attachSlider (pitchDrift_.getSlider(),   P::kPitchDrift);
    // (kRandom param remains in APVTS but is no longer surfaced in the GUI.)
    attachSlider (mix_.getSlider(),          P::kMix);
    attachButton (syncBtn_,                  P::kSync);
    attachChoice (syncDivBox_,               P::kSyncDiv);

    // ---- Custom widget bindings ------------------------------------------------
    // ParameterAttachment keeps host automation, session restore, and direct
    // mouse interaction on one source of truth.  None of these controls retain
    // a parallel value in the editor.
    auto choiceValue = [] (int index, int /*count*/) { return (float) index; };

    if (auto* mode = s.getParameter (P::kMode))
    {
        modeAttach_ = std::make_unique<juce::ParameterAttachment> (
            *mode, [this] (float value)
            {
                modeList_.setSelectedIndex (juce::roundToInt (value));
            });
        modeAttach_->sendInitialUpdate();
        modeList_.onSelected = [this, choiceValue] (int index)
        {
            modeAttach_->setValueAsCompleteGesture (choiceValue (index, P::modeNames().size()));
        };
        modeList_.onShiftSelected = [this] (int index) { applyModeCurvePreset (index); };
    }

    if (auto* quality = s.getParameter (P::kQuality))
    {
        qualityAttach_ = std::make_unique<juce::ParameterAttachment> (
            *quality, [this] (float value)
            {
                qualityList_.setSelectedIndex (juce::roundToInt (value));
            });
        qualityAttach_->sendInitialUpdate();
        qualityList_.onSelected = [this, choiceValue] (int index)
        {
            qualityAttach_->setValueAsCompleteGesture (choiceValue (index, P::qualityNames().size()));
        };
    }

    // KILL button — bidirectional sync with the bool parameter via ParameterAttachment.
    // ParameterAttachment is JUCE's general-purpose helper: GUI -> param via setValueAsCompleteGesture,
    // param -> GUI via the supplied lambda (called on the message thread).
    if (auto* killParam = s.getParameter (P::kKill))
    {
        killAttach_ = std::make_unique<juce::ParameterAttachment> (
            *killParam,
            [this] (float newValue) { kill_.setLatched (newValue > 0.5f); });
        killAttach_->sendInitialUpdate();
        kill_.onPressedChange = [this] (bool latched)
        {
            killAttach_->setValueAsCompleteGesture (latched ? 1.0f : 0.0f);
        };
    }

    if (auto* direction = s.getParameter (P::kDirection))
    {
        directionAttach_ = std::make_unique<juce::ParameterAttachment> (
            *direction, [this] (float value)
            {
                reverseSwitch_.setPosition (juce::roundToInt (value));
            });
        directionAttach_->sendInitialUpdate();
        reverseSwitch_.onPositionChanged = [this, choiceValue] (int index)
        {
            directionAttach_->setValueAsCompleteGesture (choiceValue (index, 3));
        };
    }

    if (auto* loopActive = s.getParameter (P::kLoopActive))
    {
        loopActiveAttach_ = std::make_unique<juce::ParameterAttachment> (
            *loopActive, [this] (float) { syncBeatLoopFromParameters(); });
        loopActiveAttach_->sendInitialUpdate();
    }
    if (auto* loopLength = s.getParameter (P::kLoopLen))
    {
        loopLengthAttach_ = std::make_unique<juce::ParameterAttachment> (
            *loopLength, [this] (float) { syncBeatLoopFromParameters(); });
        loopLengthAttach_->sendInitialUpdate();
    }
    beatLoops_.onLoopChanged = [this, choiceValue] (int index, bool on)
    {
        if (on && index >= 0)
            loopLengthAttach_->setValueAsCompleteGesture (choiceValue (index, P::loopLenNames().size()));
        loopActiveAttach_->setValueAsCompleteGesture (on ? 1.0f : 0.0f);
    };

    // Curves — initialise the editor widgets from whatever the processor has
    // (defaults from DualCurve.h are straight lines; setStateInformation can
    // restore saved curves on top). Wire up the change callbacks.
    startCurve_.setCurve (proc_.getCurves().getStart());
    stopCurve_ .setCurve (proc_.getCurves().getStop());
    startCurve_.onCurveChanged = [this] (CurveShape c)
    {
        proc_.getCurves().setStart (std::move (c));
        observedCurveRevision_ = proc_.getCurves().getRevision();
    };
    stopCurve_.onCurveChanged = [this] (CurveShape c)
    {
        proc_.getCurves().setStop (std::move (c));
        observedCurveRevision_ = proc_.getCurves().getRevision();
    };
    observedCurveRevision_ = proc_.getCurves().getRevision();

    // Footer buttons — preset persistence
    saveBtn_.onClick   = [this]() { savePreset(); };
    saveAsBtn_.onClick = [this]() { savePresetAs(); };
    deleteBtn_.onClick = [this]() { deletePreset(); };
    startTimerHz (30);
}

TapeStop9000Editor::~TapeStop9000Editor()
{
    stopTimer();
    proc_.setDisplayEnabled (false);
    setLookAndFeel (nullptr);
}

void TapeStop9000Editor::syncBeatLoopFromParameters()
{
    // Attachment callbacks can run before APVTS updates its raw value cache.
    // Read the live pair so a second click sees the pad selected by the first.
    auto& state = proc_.getState();
    const auto* length = state.getParameter (P::kLoopLen);
    const bool active = state.getParameter (P::kLoopActive)->getValue() > 0.5f;
    const int index = juce::roundToInt (length->convertFrom0to1 (length->getValue()));
    beatLoops_.setActiveIndex (active ? index : -1);
}

void TapeStop9000Editor::timerCallback()
{
    if (++updateTicks_ >= 60)
    {
        updateTicks_ = 0;
        if (isShowing() && ! juce::Component::isMouseButtonDownAnywhere())
        {
            const auto tag = releases_->poll (JucePlugin_VersionString);
            if (tag.isNotEmpty())
            {
                const auto options = juce::MessageBoxOptions()
                    .withTitle ("TapeStop 9000")
                    .withMessage ("TapeStop 9000 " + tag + " is available on GitHub.")
                    .withAssociatedComponent (this)
                    .withButton ("View release")
                    .withButton ("Later");
                updatePrompt_ = juce::AlertWindow::showScopedAsync (options, [] (int choice)
                {
                    if (choice == 1)
                        juce::URL (ReleaseCheck::releasesPage()).launchInDefaultBrowser();
                });
            }
        }
    }

    const auto meters = proc_.takeMeterPeaks();
    inMeter_.update (meters.input, meters.channels);
    outMeter_.update (meters.output, meters.channels);

    const auto revision = proc_.getCurves().getRevision();
    if (revision != observedCurveRevision_)
    {
        startCurve_.setCurve (proc_.getCurves().getStart());
        stopCurve_.setCurve (proc_.getCurves().getStop());
        observedCurveRevision_ = revision;
    }

    const auto state = (TapeStopEngine::State) proc_.getDisplayEngineState();
    const float progress = proc_.getDisplayCurveProgress();
    startCurve_.setPlaybackProgress (progress, state == TapeStopEngine::State::Starting);
    stopCurve_ .setPlaybackProgress (progress, state == TapeStopEngine::State::Stopping);

    const int loopState = proc_.getDisplayLoopState();
    beatLoops_.setTransportState ((loopState & 1) != 0, (loopState & 2) != 0);
    syncBeatLoopFromParameters();

    const bool synced = proc_.getState().getRawParameterValue (P::kSync)->load() > 0.5f;
    timeKnob_.setSynced (synced);
    syncDivBox_.setEnabled (synced);
    syncDivBox_.setAlpha (synced ? 1.f : .55f);
}

// ─────────────────────────────────────────────────────────────────────────────
// Preset system
// ─────────────────────────────────────────────────────────────────────────────

juce::File TapeStop9000Editor::getPresetDir() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("BadAssAudio")
                   .getChildFile ("TapeStop9000")
                   .getChildFile ("Presets");
    if (! dir.exists()) dir.createDirectory();
    return dir;
}

void TapeStop9000Editor::refreshPresetList()
{
    const auto currentText = presetBox_.getText();
    const bool wasUser = presetBox_.getSelectedId() >= Factory::firstUserId;

    // Rebuild: factory presets + user presets from disk
    presetBox_.clear (juce::dontSendNotification);
    presetBox_.addItem (initName, 1);
    presetBox_.addSeparator();
    int index = 0;
    while (index < (int) std::size (Factory::presets))
    {
        const juce::String bank = Factory::presets[index].bank;
        juce::PopupMenu menu;
        while (index < (int) std::size (Factory::presets) && bank == Factory::presets[index].bank)
        {
            menu.addItem (index + 2, Factory::presets[index].name);
            ++index;
        }
        presetBox_.getRootMenu()->addSubMenu (bank, menu);
    }

    auto dir = getPresetDir();
    juce::StringArray userNames;
    for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.xml"))
    {
        const auto name = f.getFileNameWithoutExtension();
        // Keep pre-existing user files accessible even if a new factory name matches.
        userNames.add (name);
    }
    userNames.sort (true);
    if (! userNames.isEmpty()) presetBox_.addSectionHeading ("User presets");
    int id = Factory::firstUserId;
    for (const auto& name : userNames)
        presetBox_.addItem (name, id++);

    const auto userIndex = userNames.indexOf (currentText);
    if (wasUser && userIndex >= 0)
        presetBox_.setSelectedId (Factory::firstUserId + userIndex, juce::dontSendNotification);
    else
        selectPresetByName (currentText.isNotEmpty() ? currentText : initName);
}

void TapeStop9000Editor::selectPresetByName (const juce::String& name)
{
    for (int index = 0; index < presetBox_.getNumItems(); ++index)
    {
        if (presetBox_.getItemText (index).equalsIgnoreCase (name))
        {
            presetBox_.setSelectedId (presetBox_.getItemId (index), juce::dontSendNotification);
            return;
        }
    }

    presetBox_.setSelectedId (1, juce::dontSendNotification);
}

void TapeStop9000Editor::loadPresetFromCombo()
{
    const int id = presetBox_.getSelectedId();
    if (id <= 0) return;

    if (id < Factory::firstUserId)
    {
        applyPreset (Factory::makeState (id));
        return;
    }

    auto file = getPresetDir().getChildFile (presetBox_.getText() + ".xml");
    if (auto xml = juce::XmlDocument::parse (file))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        state.removeProperty ("factoryName", nullptr);
        applyPreset (state);
    }
}

void TapeStop9000Editor::savePreset()
{
    const auto name = presetBox_.getText();
    if (presetBox_.getSelectedId() < Factory::firstUserId || name.isEmpty())
    {
        savePresetAs();
        return;
    }

    auto f = getPresetDir().getChildFile (name + ".xml");
    auto state = proc_.createCompleteState();
    auto xml = state.createXml();
    if (xml != nullptr)
    {
        juce::TemporaryFile temporary (f);
        if (xml->writeTo (temporary.getFile(), {}))
            temporary.overwriteTargetFileWithTemporary();
    }
}

void TapeStop9000Editor::savePresetAs()
{
    auto chooser = std::make_shared<juce::FileChooser> (
        "Save preset as...", getPresetDir(), "*.xml");
    auto safeEditor = juce::Component::SafePointer<TapeStop9000Editor> (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                          | juce::FileBrowserComponent::canSelectFiles
                          | juce::FileBrowserComponent::warnAboutOverwriting,
        [safeEditor, chooser] (const juce::FileChooser& fc)
        {
            auto* editor = safeEditor.getComponent();
            if (editor == nullptr)
                return;

            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (! f.hasFileExtension ("xml")) f = f.withFileExtension (".xml");
            if (f.getParentDirectory() != editor->getPresetDir())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                         "TapeStop 9000 preset",
                                                         "Save user presets in the TapeStop 9000 preset folder so they can be recalled from this menu.");
                return;
            }
            if (isFactoryPresetName (f.getFileNameWithoutExtension()))
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                         "TapeStop 9000 preset",
                                                         "That name is reserved for a factory preset. Choose a different name.");
                return;
            }
            auto state = editor->proc_.createCompleteState();
            state.removeProperty ("factoryName", nullptr);
            auto xml = state.createXml();
            if (xml != nullptr)
            {
                juce::TemporaryFile temporary (f);
                if (xml->writeTo (temporary.getFile(), {}))
                    temporary.overwriteTargetFileWithTemporary();
            }
            editor->proc_.getState().state.removeProperty ("factoryName", nullptr);
            editor->refreshPresetList();
            editor->selectPresetByName (f.getFileNameWithoutExtension());
        });
}

void TapeStop9000Editor::deletePreset()
{
    const auto name = presetBox_.getText();
    if (presetBox_.getSelectedId() < Factory::firstUserId || name.isEmpty()) return;

    auto f = getPresetDir().getChildFile (name + ".xml");
    if (f.existsAsFile())
    {
        f.deleteFile();
        refreshPresetList();
        presetBox_.setSelectedId (1, juce::dontSendNotification);
    }
}

void TapeStop9000Editor::applyPreset (const juce::ValueTree& state)
{
    if (proc_.restoreCompleteState (state))
    {
        startCurve_.setCurve (proc_.getCurves().getStart());
        stopCurve_.setCurve (proc_.getCurves().getStop());
        observedCurveRevision_ = proc_.getCurves().getRevision();
    }
}

void TapeStop9000Editor::applyModeCurvePreset (int modeIndex)
{
    // The explicit Shift-click gesture recalls both mode curves.
    CurveShape stopCurve;
    CurveShape startCurve;

    switch (modeIndex)
    {
        case 0: // TAPE — smooth S-curve stop
            stopCurve.nodes   = { {0.f, 1.f}, {0.7f, 0.15f}, {1.f, 0.f} };
            stopCurve.tension = { 0.3f, 0.5f };
            startCurve.nodes   = { {0.f, 0.f}, {0.3f, 0.8f}, {1.f, 1.f} };
            startCurve.tension = { -0.3f, -0.2f };
            break;
        case 1: // VINYL — long exponential tail
            stopCurve.nodes   = { {0.f, 1.f}, {0.4f, 0.5f}, {0.8f, 0.05f}, {1.f, 0.f} };
            stopCurve.tension = { 0.1f, 0.6f, 0.7f };
            startCurve.nodes   = { {0.f, 0.f}, {0.6f, 0.9f}, {1.f, 1.f} };
            startCurve.tension = { -0.5f, -0.1f };
            break;
        case 2: // POWER LOSS — sudden drop then slow fade
            stopCurve.nodes   = { {0.f, 1.f}, {0.2f, 0.3f}, {0.5f, 0.1f}, {1.f, 0.f} };
            stopCurve.tension = { 0.7f, 0.3f, 0.5f };
            startCurve.nodes   = { {0.f, 0.f}, {0.8f, 0.7f}, {1.f, 1.f} };
            startCurve.tension = { -0.6f, -0.3f };
            break;
        case 3: // MELT — erratic, wobbly
            stopCurve.nodes   = { {0.f, 1.f}, {0.3f, 0.7f}, {0.5f, 0.4f}, {0.7f, 0.1f}, {1.f, 0.f} };
            stopCurve.tension = { -0.4f, 0.6f, -0.3f, 0.5f };
            startCurve.nodes   = { {0.f, 0.f}, {0.4f, 0.6f}, {0.7f, 0.9f}, {1.f, 1.f} };
            startCurve.tension = { 0.3f, -0.5f, -0.1f };
            break;
        case 4: // DRUNK MOTOR — random stutters
            stopCurve.nodes   = { {0.f, 1.f}, {0.2f, 0.8f}, {0.3f, 0.5f}, {0.5f, 0.6f}, {0.7f, 0.2f}, {1.f, 0.f} };
            stopCurve.tension = { 0.2f, -0.5f, 0.4f, -0.3f, 0.6f };
            startCurve.nodes   = { {0.f, 0.f}, {0.2f, 0.3f}, {0.4f, 0.7f}, {0.6f, 0.5f}, {1.f, 1.f} };
            startCurve.tension = { -0.2f, 0.4f, -0.6f, -0.2f };
            break;
        case 5: // GRAVITY — slow then accelerating
            stopCurve.nodes   = { {0.f, 1.f}, {0.5f, 0.8f}, {0.8f, 0.3f}, {1.f, 0.f} };
            stopCurve.tension = { -0.6f, -0.3f, 0.7f };
            startCurve.nodes   = { {0.f, 0.f}, {0.5f, 0.2f}, {1.f, 1.f} };
            startCurve.tension = { 0.6f, 0.2f };
            break;
        case 6: // REVERSE BRAKE — sharp drop with overshoot feel
            stopCurve.nodes   = { {0.f, 1.f}, {0.5f, 0.15f}, {0.8f, 0.02f}, {1.f, 0.f} };
            stopCurve.tension = { 0.6f, 0.4f, 0.7f };
            startCurve.nodes   = { {0.f, 0.f}, {0.7f, 0.8f}, {1.f, 1.f} };
            startCurve.tension = { -0.4f, -0.1f };
            break;
        default:
            return;
    }

    stopCurve_.setCurve (stopCurve);
    startCurve_.setCurve (startCurve);
    proc_.getCurves().setBoth ({ startCurve, stopCurve });
    observedCurveRevision_ = proc_.getCurves().getRevision();
}

namespace
{
using Box = juce::Rectangle<float>;
// Shared design coordinates for engraved legends and interactive components.
const Box inputBay { 12, 237, 62, 335 }, outputBay { 1126, 237, 62, 335 };
const Box modeBay { 82, 237, 164, 176 }, qualityBay { 798, 237, 166, 176 };
const Box physics { 254, 237, 536, 176 }, brake { 972, 237, 146, 176 };
const Box startBay { 82, 421, 366, 151 }, stopBay { 456, 421, 366, 151 };
const Box monitor { 830, 421, 288, 151 };
const Box character { 12, 580, 348, 156 }, instability { 368, 580, 268, 156 };
const Box loops { 644, 580, 248, 156 }, direction { 900, 580, 176, 156 };
const Box mixBay { 1084, 580, 104, 156 };

const Box physicsControls = physics.reduced (5, 6);
const Box presetRail { 228, 751, 744, 43 };

Box interior (Box box) { return box.withTrimmedTop (26).reduced (6, 4); }

void drawFastener (juce::Graphics& g, float x, float y)
{
    g.setColour (juce::Colour (0xff08080a));
    g.fillEllipse (x - 3.5f, y - 3.5f, 7.f, 7.f);
    g.setColour (Theme::edgeLight.withAlpha (.48f));
    g.drawEllipse (x - 3.5f, y - 3.5f, 7.f, 7.f, .75f);
    g.drawLine (x - 1.65f, y + 1.25f, x + 1.65f, y - 1.25f, 1.f);
}
}

void TapeStop9000Editor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::panelMed);
    g.addTransform (juce::AffineTransform::scale (getWidth() / 1200.f, getHeight() / 800.f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff303135), 0, 225,
                                            juce::Colour (0xff0f0e12), 1040, 780, false));
    g.fillRect (0, 225, 1200, 575);
    g.setColour (Theme::bg);
    g.fillRect (0, 226, 1200, 7);
    g.setColour (Theme::pink.withAlpha (.34f));
    g.fillRect (0, 225, 1200, 1);
    g.setColour (Theme::edgeLight.withAlpha (.45f));
    g.fillRect (0, 233, 1200, 1);

    auto bay = [&g] (Box box, const juce::String& name, juce::Colour accent, bool display = false)
    {
        if (! g.clipRegionIntersects (box.expanded (3).getSmallestIntegerContainer()))
            return;

        g.setColour (juce::Colour (0xff050407));
        g.fillPath (Theme::cutPlate (box.expanded (2), 9.f));

        const auto frame = Theme::cutPlate (box, 8.f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff414044), box.getX(), box.getY(),
                                                juce::Colour (0xff101015), box.getRight(), box.getBottom(), false));
        g.fillPath (frame);

        const auto face = Theme::cutPlate (box.reduced (2), 6.f);
        const auto top = display ? juce::Colour (0xff141316) : juce::Colour (0xff232125);
        const auto bottom = display ? juce::Colour (0xff08090b) : juce::Colour (0xff101014);
        g.setGradientFill (juce::ColourGradient (top, box.getX(), box.getY(),
                                                bottom, box.getX(), box.getBottom(), false));
        g.fillPath (face);
        g.setColour (accent.withAlpha (display ? .30f : .40f));
        g.strokePath (face, juce::PathStrokeType (.85f));

        if (name.isNotEmpty())
        {
            const auto seam = box.reduced (7.f, 0.f).withY (box.getY() + 26.f);
            g.setColour (Theme::bg.withAlpha (.78f));
            g.drawLine (seam.getX(), seam.getY(), seam.getRight(), seam.getY(), 1.f);
            g.setColour (Theme::edgeLight.withAlpha (.23f));
            g.drawLine (seam.getX(), seam.getY() + 1.f, seam.getRight(), seam.getY() + 1.f, 1.f);
        }

        juce::Random wear ((int) box.getX() + (int) box.getY());
        for (int i = 0; i < 10; ++i)
        {
            const float dx = wear.nextFloat() * (box.getWidth() - 22.f);
            const float y = i % 2 == 0 ? box.getBottom() - 2.f : box.getY() + 2.5f;
            g.setColour (i % 3 == 0 ? Theme::edgeLight.withAlpha (.34f) : Theme::bg.withAlpha (.85f));
            g.drawLine (box.getX() + 9.f + dx, y + 1.f, box.getX() + 13.f + dx, y - 1.f, 1.45f);
        }

        if (name.isEmpty())
            return;

        if (box == loops || box == direction)
        {
            g.setFont (juce::Font (juce::FontOptions (15.f, juce::Font::plain).withKerningFactor (.045f)));
            g.setColour (Theme::textBright);
            g.drawText (name, box.withHeight (26), juce::Justification::centred);
            return;
        }
        const bool centre = box.getWidth() < 150.f;
        const float size = name == "STOP" || name == "START" ? 19.f : 17.f;
        const auto font = Theme::panelFont (size, .09f);
        const auto legend = box.withHeight (24.f).translated (0.f, 2.f).reduced (6.f, 2.f);
        const float width = (box == inputBay || box == outputBay)
                          ? legend.getWidth()
                          : juce::jmin (legend.getWidth(), juce::GlyphArrangement::getStringWidth (font, name) + 18.f);
        const auto badge = centre ? legend.withSizeKeepingCentre (width, legend.getHeight()) : legend.withWidth (width);
        const auto plate = Theme::cutPlate (badge, 4.f);
        g.setColour (accent.interpolatedWith (Theme::bg, .92f));
        g.fillPath (plate);
        g.setColour (accent.withAlpha (.57f));
        g.strokePath (plate, juce::PathStrokeType (.8f));
        g.setFont (font);
        g.setColour (accent);
        g.drawFittedText (name, badge.reduced (3.f, 0.f).toNearestInt(), juce::Justification::centred, 1);
    };

    bay (inputBay, "IN", Theme::textBright, true);
    bay (outputBay, "OUT", Theme::textBright, true);
    bay (modeBay, "MODE", Theme::pink, true);
    bay (physics, {}, Theme::edgeLight);
    for (int i = 1; i < 4; ++i)
    {
        const float x = physicsControls.getX() + i * physicsControls.getWidth() * .25f;
        g.setColour (Theme::bg);
        g.drawLine (x, physicsControls.getY() + 2.f, x, physicsControls.getBottom() - 1.f);
        g.setColour (Theme::edgeLight.withAlpha (.24f));
        g.drawLine (x + 1.f, physicsControls.getY() + 2.f, x + 1.f, physicsControls.getBottom() - 1.f);
    }
    bay (qualityBay, "ENGINE QUALITY", Theme::lime, true);
    bay (brake, "STOP", Theme::pink);
    for (const float x : { brake.getX() + 9, brake.getRight() - 41 })
        for (int i = 0; i < 4; ++i)
        {
            const float dx = x + 6.f * i;
            g.setColour (Theme::pink.withAlpha (i % 2 == 0 ? .8f : .42f));
            g.drawLine (dx, brake.getY() + 19, dx + 5.f, brake.getY() + 9, 3.3f);
        }
    bay (startBay, "START", Theme::cyan, true);
    bay (stopBay, "STOP", Theme::pink, true);
    bay (monitor, {}, Theme::cyan, true);
    bay (character, "CHARACTER", Theme::lime);
    bay (instability, "INSTABILITY", Theme::amber);
    bay (loops, "X-PAD", Theme::edgeLight);
    bay (direction, "DIRECTION", Theme::edgeLight);
    bay (mixBay, "MIX", Theme::violet);

    const Box footer { 12, 745, 1176, 53 };
    const auto footerShape = Theme::cutPlate (footer, 9.f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff252126), 0, footer.getY(),
                                            juce::Colour (0xff0b0a0d), 0, footer.getBottom(), false));
    g.fillPath (footerShape);
    g.setColour (Theme::edgeLight.withAlpha (.65f));
    g.strokePath (footerShape, juce::PathStrokeType (1.f));

    const auto rail = Theme::cutPlate (presetRail, 7.f);
    g.setColour (Theme::bg);
    g.fillPath (rail);
    g.setColour (Theme::pink.withAlpha (.33f));
    g.strokePath (rail, juce::PathStrokeType (1.f));
    for (const float x : { 33.f, 1167.f })
        drawFastener (g, x, footer.getCentreY());

    Theme::grain (g, { 0, 225, 1200, 575 }, .65f);
    g.setColour (Theme::textDim);
    g.setFont (Theme::panelFont (17.f, .10f));
    g.drawText ("PRESET", presetRail.withWidth (83.f).translated (4.f, 0.f), juce::Justification::centred);
    if (signature_)
        signature_->drawWithin (g, { 1097, 753, 39, 37 }, juce::RectanglePlacement::centred, 1.f);
}

void TapeStop9000Editor::resized()
{
    const auto scale = juce::AffineTransform::scale (getWidth() / 1200.f, getHeight() / 800.f);
    auto place = [&] (juce::Component& child, Box box)
    {
        child.setBounds (box.transformedBy (scale).toNearestIntEdges());
    };
    auto bank = [&] (Box box, std::initializer_list<KnobBlock*> knobs)
    {
        const auto width = box.getWidth() / (float) knobs.size();
        for (auto* dial : knobs)
            place (*dial, box.removeFromLeft (width));
    };
    place (banner_, {0, 0, 1200, 225});
    place (inMeter_, interior (inputBay));
    place (outMeter_, interior (outputBay));
    place (modeList_, interior (modeBay));
    place (qualityList_, interior (qualityBay));
    bank (physicsControls, { &timeKnob_, &inertiaKnob_, &frictionKnob_, &torqueKnob_ });
    place (kill_, interior (brake));
    place (startCurve_, interior (startBay));
    place (stopCurve_, interior (stopBay));
    place (liveScope_, monitor.reduced (12, 5));
    bank (interior (character), { &wow_, &flutter_, &noise_, &saturate_ });
    bank (interior (instability), { &wobble_, &dropouts_, &pitchDrift_ });
    place (beatLoops_, interior (loops).reduced (4, 4));
    place (reverseSwitch_, interior (direction).reduced (4, 4));
    place (mix_, interior (mixBay));
    auto timeColumn = physicsControls.withWidth (physicsControls.getWidth() * .25f);
    auto sync = KnobBlock::readoutArea (timeColumn).reduced (6.f, 1.f);
    place (syncBtn_, sync.removeFromLeft (48.f));
    place (syncDivBox_, sync.withTrimmedLeft (4.f));

    auto presets = presetRail.reduced (8.f, 5.f).withTrimmedLeft (80.f);
    place (presetBox_, presets.removeFromLeft (313.f));
    presets.removeFromLeft (7.f);
    place (saveBtn_, presets.removeFromLeft (92.f));
    presets.removeFromLeft (6.f);
    place (saveAsBtn_, presets.removeFromLeft (114.f));
    presets.removeFromLeft (6.f);
    place (deleteBtn_, presets);
}
