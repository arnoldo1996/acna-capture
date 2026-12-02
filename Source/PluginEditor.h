#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "UI/ArchiveView.h"
#include "UI/CaptureLookAndFeel.h"
#include "UI/DragOutButton.h"
#include "UI/LayerStrip.h"
#include "UI/SectionPanel.h"
#include "UI/TreatmentCell.h"

#include <array>
#include <memory>

namespace acna
{
class ACNACaptureAudioProcessor;

class ACNACaptureAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                              private juce::Timer
{
public:
    explicit ACNACaptureAudioProcessorEditor (ACNACaptureAudioProcessor&);
    ~ACNACaptureAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    class Chrome final : public juce::Component
    {
    public:
        explicit Chrome (ACNACaptureAudioProcessor& processor);
        void paint (juce::Graphics&) override;

    private:
        ACNACaptureAudioProcessor& processor;
    };

    void timerCallback() override;
    void configureControls();
    void layoutHeader();
    void updateLabels();
    void exportClicked();
    juce::String formatTime (double seconds) const;

    ACNACaptureAudioProcessor& processor;
    CaptureLookAndFeel lookAndFeel;

    juce::Component canvas;
    Chrome chrome;

    SectionPanel archivePanel { "ROLLING ARCHIVE", "MEMORY / 01" };
    SectionPanel capturePanel { "CAPTURE / PLAYBACK", "ENGINE / 02" };
    SectionPanel treatmentsPanel { "TREATMENT MATRIX", "PROBABILITY / 03" };
    SectionPanel layersPanel { "GENERATIVE LAYERS", "VOICES / 04" };
    SectionPanel effectsPanel { "AMBIENT EFFECTS", "WET BUS / 05" };

    ArchiveView archiveView;

    juce::TextButton freezeButton { "FREEZE" };
    juce::TextButton clearButton { "CLEAR" };
    juce::TextButton exportButton { "EXPORT 24-BIT" };
    DragOutButton dragOutButton;
    juce::TextButton randomizeButton { "RANDOMIZE" };
    juce::TextButton stackButton { "STACK" };

    juce::Slider historySlider;
    juce::Label historyLabel;
    juce::Label historyValue;
    juce::Slider sourceStartSlider;
    juce::Slider sourceLengthSlider;
    juce::Label sourceLabel;
    juce::Label sourceValue;

    juce::ComboBox captureModeBox;
    juce::ComboBox shuffleModeBox;
    juce::ComboBox divisionBox;
    juce::Slider sensitivitySlider;
    juce::Slider probabilitySlider;
    juce::Label sensitivityLabel;
    juce::Label sensitivityValue;
    juce::Label probabilityLabel;
    juce::Label probabilityValue;
    juce::Label shuffleLabel;
    juce::Label divisionLabel;
    juce::Label captureSectionLabel;
    juce::Label playbackSectionLabel;
    juce::Label tempoLabel;
    juce::Label gridNoteLabel;
    juce::Label modSectionLabel;
    std::array<juce::Slider, 5> modSliders;
    std::array<juce::Label, 5> modLabels;
    std::array<juce::Label, 5> modValues;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 5> modAttachments;
    juce::TextButton autoplayButton { "AUTOPLAY" };
    juce::TextButton holdButton { "HOLD" };
    juce::TextButton syncButton { "SYNC" };

    std::array<std::unique_ptr<TreatmentCell>, 6> treatmentCells;
    std::array<std::unique_ptr<LayerStrip>, 8> layerStrips;
    std::array<juce::Slider, 6> effectSliders;
    std::array<juce::Label, 6> effectLabels;
    std::array<juce::Label, 6> effectValues;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> historyAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sourceStartAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sourceLengthAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> captureModeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shuffleModeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> divisionAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sensitivityAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> probabilityAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> freezeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoplayAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> holdAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> stackAttachment;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 6> effectAttachments;

    juce::Label footerMessage;
    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::String transientMessage;
    double transientMessageUntil = 0.0;
    bool editorReady = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ACNACaptureAudioProcessorEditor)
};
} // namespace acna
