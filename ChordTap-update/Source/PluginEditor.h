#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

// 「MIDIをドラッグ」部分：ここをつかんでFL Studioのピアノロールやプレイリストへ落とす
class MidiDragTile : public juce::Component
{
public:
    std::function<juce::File()> getFile;
    juce::String label = juce::String::fromUTF8 ("\xe2\x87\xa9 MIDI\xe3\x82\x92\xe3\x83\x89\xe3\x83\xa9\xe3\x83\x83\xe3\x82\xb0");
    void paint (juce::Graphics& g) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
private:
    bool hover = false, dragging = false;
};

class ChordTapEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ChordTapEditor (ChordTapProcessor&);
    ~ChordTapEditor() override = default;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url);
    void onMidi (const juce::var& v);
    void onPlay (const juce::var& v);
    void timerCallback() override;
    juce::File writeMidi();

    ChordTapProcessor& proc;
    juce::WebBrowserComponent web;
    juce::ToggleButton internalBtn;
    juce::TextButton saveBtn;
    MidiDragTile dragTile;
    std::unique_ptr<juce::FileChooser> chooser;

    // 最新の進行(画面から)
    juce::MidiFile midiFile;
    juce::String midiName { "ChordTap" };
    bool hasMidi = false;

    static constexpr int barH = 46;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordTapEditor)
};
