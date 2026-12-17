#pragma once
#include "PluginProcessor.h"
#include "ReleaseCheck.h"
#include "UI/NeonLookAndFeel.h"
#include "UI/CurveEditor.h"
#include "UI/KillButton.h"
#include "UI/HeaderBanner.h"
#include "UI/ReverseSwitch.h"
#include "UI/BeatLoopBar.h"
#include "UI/LedMeter.h"
#include "UI/LiveScope.h"
#include "UI/ListSelector.h"
#include "UI/KnobBlock.h"
#include "UI/UpdatePrompt.h"

class TapeStop9000Editor : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit TapeStop9000Editor (TapeStop9000Processor&);
    ~TapeStop9000Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using Slider       = juce::Slider;
    using SliderAttach = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttach = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ChoiceAttach = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    TapeStop9000Processor& proc_;
    NeonLookAndFeel        lf_;
    juce::TooltipWindow    tooltipWindow_ { this, 700 };

    juce::SharedResourcePointer<ReleaseCheck> releases_;
    UpdatePrompt updatePrompt_;
    int updateTicks_ = 0;

    HeaderBanner   banner_;
    std::unique_ptr<juce::Drawable> signature_;
    KillButton     kill_;

    // Left column knobs
    KnobBlock timeKnob_     { "TIME",     Theme::pink, false };
    KnobBlock inertiaKnob_  { "INERTIA",  Theme::orange };
    KnobBlock frictionKnob_ { "FRICTION", Theme::amber };
    KnobBlock torqueKnob_   { "TORQUE",   Theme::amber };

    // One transport-sync pair. The previous duplicate pair controlled the
    // exact same parameters and added clutter without adding capability.
    juce::TextButton   syncBtn_      { "SYNC" };
    juce::ComboBox     syncDivBox_;

    ListSelector modeList_    { P::modeNames(),    Theme::pink,  "" };
    ListSelector qualityList_ { P::qualityNames(), Theme::lime, "" };

    // Curve editors (replace the ADSR block)
    CurveEditor startCurve_ { CurveEditor::Direction::StartUp,  Theme::cyan };
    CurveEditor stopCurve_  { CurveEditor::Direction::StopDown, Theme::pink };

    // Bottom rows
    KnobBlock wow_       { "WOW",       Theme::lime };
    KnobBlock flutter_   { "FLUTTER",   Theme::lime };
    KnobBlock noise_     { "NOISE",     Theme::lime };
    KnobBlock saturate_  { "SATURATE",  Theme::lime };

    // Random remains available to host automation.
    KnobBlock wobble_    { "WOBBLE",    Theme::amber };
    KnobBlock dropouts_  { "DROPOUTS",  Theme::amber };
    KnobBlock pitchDrift_{ "PITCH DRIFT", Theme::amber };

    // Performance section: direction rocker + beat-loop pads. Rebound remains
    // a host-visible advanced parameter but has no redundant hidden widget.
    ReverseSwitch reverseSwitch_;
    BeatLoopBar   beatLoops_;

    // Output — only the dry/wet MIX knob is exposed; INPUT and OUTPUT gain
    // params still exist in the parameter tree but aren't shown (they default
    // to 0 dB). Meters remain.
    KnobBlock mix_      { "MIX",    Theme::violet };
    LedMeter  inMeter_, outMeter_;
    LiveScope liveScope_ { proc_ };

    // Footer / preset
    juce::ComboBox   presetBox_;
    juce::TextButton saveBtn_      { "SAVE" };
    juce::TextButton saveAsBtn_    { "SAVE AS..." };
    juce::TextButton deleteBtn_    { "DELETE" };

    // Preset system
    void loadPresetFromCombo();
    void savePreset();
    void savePresetAs();
    void deletePreset();
    void refreshPresetList();
    void selectPresetByName (const juce::String& name);
    juce::File getPresetDir() const;
    void applyPreset (const juce::ValueTree& state);
    void applyModeCurvePreset (int modeIndex);
    void syncBeatLoopFromParameters();
    void timerCallback() override;

    // APVTS attachments
    std::vector<std::unique_ptr<SliderAttach>> sliderAttach_;
    std::vector<std::unique_ptr<ButtonAttach>> buttonAttach_;
    std::vector<std::unique_ptr<ChoiceAttach>> choiceAttach_;

    // Bidirectional sync for the custom KILL button (which isn't a juce::Button).
    // ParameterAttachment is JUCE's standard helper for non-Slider/non-Button widgets.
    std::unique_ptr<juce::ParameterAttachment> killAttach_;
    std::unique_ptr<juce::ParameterAttachment> modeAttach_;
    std::unique_ptr<juce::ParameterAttachment> qualityAttach_;
    std::unique_ptr<juce::ParameterAttachment> directionAttach_;
    std::unique_ptr<juce::ParameterAttachment> loopActiveAttach_;
    std::unique_ptr<juce::ParameterAttachment> loopLengthAttach_;

    std::uint64_t observedCurveRevision_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeStop9000Editor)
};
