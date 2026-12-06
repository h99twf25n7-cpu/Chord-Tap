#include "PluginEditor.h"
#include "BinaryData.h"

static juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

//==============================================================================
void MidiDragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (juce::Colours::white.withAlpha (hover ? 0.18f : 0.08f));
    g.fillRoundedRectangle (r, r.getHeight() / 2);
    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.drawRoundedRectangle (r, r.getHeight() / 2, 1.0f);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (label, getLocalBounds(), juce::Justification::centred);
}

void MidiDragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 4 || ! getFile) return;
    auto f = getFile();
    if (! f.existsAsFile()) return;
    dragging = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this,
                                                                [this] { dragging = false; });
}

//==============================================================================
ChordTapEditor::ChordTapEditor (ChordTapProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      web (juce::WebBrowserComponent::Options {}
               .withNativeIntegrationEnabled()
               .withKeepPageLoadedWhenBrowserIsHidden()
               .withResourceProvider ([this] (const juce::String& url) { return getResource (url); })
               .withInitialisationData ("state", p.uiState)
               .withEventListener ("note", [this] (const juce::var& v)
                   {
                       NoteEvent e;
                       e.note = (int) v["m"];
                       e.vel = (int) v["v"];
                       e.when = (double) v["w"];
                       e.dur = (double) v["d"];
                       proc.pushNote (e);
                   })
               .withEventListener ("alloff", [this] (const juce::var&) { proc.allNotesOff(); })
               .withEventListener ("save", [this] (const juce::var& v) { proc.uiState = v["json"].toString(); })
               .withEventListener ("midi", [this] (const juce::var& v) { onMidi (v); })
               .withEventListener ("play", [this] (const juce::var& v) { onPlay (v); })
               .withEventListener ("stop", [this] (const juce::var&) { proc.stopLoop(); }))
{
    addAndMakeVisible (web);

    internalBtn.setButtonText (U ("\xe5\x86\x85\xe8\x94\xb5\xe9\x9f\xb3")); // 内蔵音
    internalBtn.setToggleState (proc.internalSound->get(), juce::dontSendNotification);
    internalBtn.setColour (juce::ToggleButton::textColourId, juce::Colours::white);
    internalBtn.setColour (juce::ToggleButton::tickColourId, juce::Colours::white);
    internalBtn.setColour (juce::ToggleButton::tickDisabledColourId, juce::Colours::grey);
    internalBtn.onClick = [this] { *proc.internalSound = internalBtn.getToggleState(); };
    addAndMakeVisible (internalBtn);

    saveBtn.setButtonText (U ("MIDI\xe4\xbf\x9d\xe5\xad\x98")); // MIDI保存
    saveBtn.setColour (juce::TextButton::buttonColourId, juce::Colours::black);
    saveBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    saveBtn.onClick = [this]
    {
        auto src = writeMidi();
        if (! src.existsAsFile()) return;
        chooser = std::make_unique<juce::FileChooser> (U ("MIDI\xe3\x82\x92\xe4\xbf\x9d\xe5\xad\x98"),
            juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (src.getFileName()), "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [src] (const juce::FileChooser& fc)
                              {
                                  auto dst = fc.getResult();
                                  if (dst != juce::File()) src.copyFileTo (dst.withFileExtension ("mid"));
                              });
    };
    addAndMakeVisible (saveBtn);

    dragTile.getFile = [this] { return writeMidi(); };
    addAndMakeVisible (dragTile);

    setResizable (true, true);
    setResizeLimits (360, 560, 1000, 1400);
    setSize (440, 820);

    web.goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
    startTimerHz (20);
}

void ChordTapEditor::onPlay (const juce::var& v)
{
    std::vector<ChordTapProcessor::LoopEv> evs;
    if (auto* arr = v["evb"].getArray())
    {
        evs.reserve ((size_t) arr->size());
        for (auto& e : *arr)
            if (e.isArray() && e.size() >= 4)
                evs.push_back ({ juce::jmax (0.0, (double) e[1]), juce::jmax (0.01, (double) e[2]), (int) e[0], (int) e[3] });
    }
    proc.setLoop (std::move (evs), (double) v["beats"], (double) v["bpm"], (bool) v["restart"]);
}

void ChordTapEditor::timerCallback()
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("playing", proc.isLooping());
    o->setProperty ("beat", proc.getLoopPos());
    web.emitEventIfBrowserIsVisible ("pos", juce::var (o));
}

void ChordTapEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colours::black); }

void ChordTapEditor::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromBottom (barH).reduced (8, 7);
    web.setBounds (r);
    internalBtn.setBounds (bar.removeFromLeft (84));
    saveBtn.setBounds (bar.removeFromRight (90));
    bar.removeFromRight (6);
    dragTile.setBounds (bar);
}

std::optional<juce::WebBrowserComponent::Resource> ChordTapEditor::getResource (const juce::String& url)
{
    auto path = url.fromFirstOccurrenceOf ("/", false, false).upToFirstOccurrenceOf ("?", false, false);
    if (path.isEmpty() || path == "index.html")
    {
        juce::WebBrowserComponent::Resource res;
        auto* d = reinterpret_cast<const std::byte*> (BinaryData::index_html);
        res.data.assign (d, d + BinaryData::index_htmlSize);
        res.mimeType = "text/html; charset=utf-8";
        return res;
    }
    return std::nullopt;
}

void ChordTapEditor::onMidi (const juce::var& v)
{
    const double bpm = juce::jmax (1.0, (double) v["bpm"]);
    const double spb = 60.0 / bpm;
    const int ppq = 960;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::llround (spb * 1000000.0)), 0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, v["name"].toString()), 0);

    if (auto* ev = v["ev"].getArray())
    {
        for (auto& e : *ev)
        {
            if (! e.isArray() || e.size() < 4) continue;
            const int note = juce::jlimit (0, 127, (int) e[0]);
            const double t = juce::jmax (0.0, (double) e[1]);
            const double d = juce::jmax (0.01, (double) e[2]);
            const int vel = juce::jlimit (1, 127, (int) e[3]);
            const double on = std::round (t / spb * ppq);
            const double off = juce::jmax (on + 1.0, std::round ((t + d) / spb * ppq));
            seq.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) vel), on);
            seq.addEvent (juce::MidiMessage::noteOff (1, note), off);
        }
    }
    const double endTick = (double) v["beats"] * ppq;
    seq.updateMatchedPairs();
    seq.addEvent (juce::MidiMessage::endOfTrack(), juce::jmax (endTick, seq.getEndTime()));

    midiFile.clear();
    midiFile.setTicksPerQuarterNote (ppq);
    midiFile.addTrack (seq);
    midiName = v["name"].toString();
    hasMidi = true;
}

juce::File ChordTapEditor::writeMidi()
{
    if (! hasMidi) return {};
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ChordTap");
    dir.createDirectory();
    auto safe = juce::File::createLegalFileName (midiName).trim();
    if (safe.isEmpty()) safe = "ChordTap";
    auto f = dir.getChildFile (safe + ".mid");
    f.deleteFile();
    juce::FileOutputStream os (f);
    if (! os.openedOk()) return {};
    midiFile.writeTo (os);
    os.flush();
    return f;
}
