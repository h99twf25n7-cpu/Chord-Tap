#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
// Web版と同じ音：三角波 + 1オクターブ上のサイン(0.25)
struct TapSound : juce::SynthesiserSound
{
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

struct TapVoice : juce::SynthesiserVoice
{
    bool canPlaySound (juce::SynthesiserSound* s) override { return dynamic_cast<TapSound*> (s) != nullptr; }

    void startNote (int note, float velocity, juce::SynthesiserSound*, int) override
    {
        freq = juce::MidiMessage::getMidiNoteInHertz (note);
        phase = 0;
        // Web版の音量に戻す（JS側: vel = 30 + v/0.22*97）
        amp = juce::jmax (0.02f, (velocity * 127.0f - 30.0f) / 97.0f * 0.22f) * 1.6f;
        env = 0;
        stage = Attack;
    }

    void stopNote (float, bool allowTailOff) override
    {
        if (allowTailOff && stage != Idle) stage = Release;
        else { stage = Idle; clearCurrentNote(); }
    }

    void pitchWheelMoved (int) override {}
    void controllerMoved (int, int) override {}

    void renderNextBlock (juce::AudioBuffer<float>& out, int start, int num) override
    {
        if (stage == Idle) return;
        const double sr = getSampleRate();
        const double inc = freq / sr;
        const float atk = (float) (1.0 / (0.006 * sr));
        const float dec = (float) (1.0 - std::exp (-1.0 / (0.5 * sr)));
        const float rel = (float) (1.0 - std::exp (-1.0 / (0.08 * sr)));

        for (int i = 0; i < num; ++i)
        {
            switch (stage)
            {
                case Attack:  env += atk; if (env >= 1.0f) { env = 1.0f; stage = Decay; } break;
                case Decay:   env += (0.2f - env) * dec; break;
                case Release: env -= env * rel; if (env < 0.0005f) { stage = Idle; clearCurrentNote(); return; } break;
                case Idle:    return;
            }
            const double p = phase - std::floor (phase);
            const float tri = (float) (p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p);
            const float sn = (float) std::sin (juce::MathConstants<double>::twoPi * 2.0 * phase);
            const float s = (tri + 0.25f * sn) * env * amp;
            phase += inc;
            for (int c = 0; c < out.getNumChannels(); ++c)
                out.addSample (c, start + i, s);
        }
    }

    enum Stage { Idle, Attack, Decay, Release };
    Stage stage = Idle;
    double freq = 440, phase = 0;
    float amp = 0, env = 0;
};
} // namespace

ChordTapProcessor::ChordTapProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    addParameter (internalSound = new juce::AudioParameterBool ({ "internal", 1 }, "Internal Sound", true));
    for (int i = 0; i < 32; ++i) synth.addVoice (new TapVoice());
    synth.addSound (new TapSound());
    pending.reserve (2048);
}

bool ChordTapProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& o = layouts.getMainOutputChannelSet();
    return o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono();
}

void ChordTapProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    synth.setCurrentPlaybackSampleRate (sampleRate);
    reverb.setSampleRate (sampleRate);
    juce::Reverb::Parameters p;
    p.roomSize = 0.75f; p.damping = 0.4f; p.wetLevel = 0.22f; p.dryLevel = 0.8f; p.width = 1.0f;
    reverb.setParameters (p);
}

void ChordTapProcessor::pushNote (const NoteEvent& e)
{
    NoteEvent ev = e;
    ev.base = samplePos.load();
    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) fifoData[(size_t) s1] = ev;
    else if (n2 > 0) fifoData[(size_t) s2] = ev;
    fifo.finishedWrite (n1 + n2);
}

void ChordTapProcessor::setLoop (std::vector<LoopEv> evs, double beats, double bpm, bool restart)
{
    const juce::SpinLock::ScopedLockType sl (loopLock);
    loopIncoming = std::move (evs);
    loopBeats = juce::jmax (0.25, beats);
    loopBpm = juce::jlimit (20.0, 400.0, bpm);
    loopDirty = true;
    loopRestart = loopRestart || restart || ! looping.load();
    stopRequest.store (false);
    looping.store (true);
}

void ChordTapProcessor::stopLoop()
{
    stopRequest.store (true);
    looping.store (false);
}

void ChordTapProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int num = buffer.getNumSamples();
    const int64_t blockStart = samplePos.load();
    const int64_t blockEnd = blockStart + num;

    // 画面からの音を受け取る
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        auto take = [&] (int idx)
        {
            const auto& e = fifoData[(size_t) idx];
            const int64_t st = e.base + (int64_t) std::llround (juce::jmax (0.0, e.when) * sr);
            const int64_t en = st + juce::jmax ((int64_t) 1, (int64_t) std::llround (e.dur * sr));
            if (pending.size() < 4000)
                pending.push_back ({ juce::jmax (st, blockStart), en, juce::jlimit (0, 127, e.note), juce::jlimit (1, 127, e.vel), false });
        };
        for (int i = 0; i < n1; ++i) take (s1 + i);
        for (int i = 0; i < n2; ++i) take (s2 + i);
        fifo.finishedRead (n1 + n2);
    }

    juce::MidiBuffer gen;

    // ループ再生：このブロックで鳴る音を予約
    if (stopRequest.exchange (false))
    {
        const juce::SpinLock::ScopedLockType sl (loopLock);
        loopEvs.clear();
        loopIncoming.clear();
        loopDirty = false;
        allOffRequest.store (true);
    }
    if (looping.load())
    {
        const juce::SpinLock::ScopedTryLockType sl (loopLock);
        if (sl.isLocked())
        {
            if (loopDirty)
            {
                std::swap (loopEvs, loopIncoming);
                loopDirty = false;
                if (loopRestart) { posBeats = 0; loopRestart = false; }
                if (posBeats >= loopBeats) posBeats = std::fmod (posBeats, loopBeats);
            }
            const double bps = loopBpm / 60.0 / sr; // 1サンプルあたりの拍
            const double blockBeats = num * bps;
            const double p0 = posBeats, p1 = p0 + blockBeats;
            for (const auto& e : loopEvs)
            {
                double tt = e.t;
                if (tt < p0) tt += loopBeats;
                if (tt >= p0 && tt < p1 && pending.size() < 4000)
                {
                    const int64_t st = blockStart + (int64_t) ((tt - p0) / bps);
                    const int64_t en = st + juce::jmax ((int64_t) 1, (int64_t) (e.d / bps));
                    pending.push_back ({ st, en, juce::jlimit (0, 127, e.note), juce::jlimit (1, 127, e.vel), false });
                }
            }
            posBeats = std::fmod (p1, loopBeats);
            uiPos.store (posBeats);
        }
    }

    if (allOffRequest.exchange (false))
    {
        for (auto& p : pending)
            if (p.on && --noteCount[(size_t) p.note] <= 0) { noteCount[(size_t) p.note] = 0; gen.addEvent (juce::MidiMessage::noteOff (1, p.note), 0); }
        pending.clear();
        synth.allNotesOff (0, true);
    }

    // 鳴らす・止める（同じ高さが重なっても途中で切らない）
    for (size_t i = 0; i < pending.size();)
    {
        auto& p = pending[i];
        if (! p.on && p.start < blockEnd)
        {
            const int off = (int) juce::jlimit ((int64_t) 0, (int64_t) num - 1, p.start - blockStart);
            if (noteCount[(size_t) p.note] > 0) gen.addEvent (juce::MidiMessage::noteOff (1, p.note), off);
            gen.addEvent (juce::MidiMessage::noteOn (1, p.note, (juce::uint8) p.vel), off);
            ++noteCount[(size_t) p.note];
            p.on = true;
        }
        if (p.on && p.end < blockEnd)
        {
            const int off = (int) juce::jlimit ((int64_t) 0, (int64_t) num - 1, p.end - blockStart);
            if (--noteCount[(size_t) p.note] <= 0)
            {
                noteCount[(size_t) p.note] = 0;
                gen.addEvent (juce::MidiMessage::noteOff (1, p.note), off);
            }
            pending[i] = pending.back();
            pending.pop_back();
            continue;
        }
        ++i;
    }

    // 入ってきたMIDI(鍵盤など)も一緒に
    gen.addEvents (midi, 0, num, 0);

    buffer.clear();
    if (internalSound->get())
    {
        synth.renderNextBlock (buffer, gen, 0, num);
        if (buffer.getNumChannels() >= 2) reverb.processStereo (buffer.getWritePointer (0), buffer.getWritePointer (1), num);
        else reverb.processMono (buffer.getWritePointer (0), num);
        for (int c = 0; c < buffer.getNumChannels(); ++c)
        {
            auto* d = buffer.getWritePointer (c);
            for (int i = 0; i < num; ++i) d[i] = std::tanh (d[i] * 0.9f);
        }
    }

    midi.swapWith (gen); // 他の音源へMIDIを出す
    samplePos.store (blockEnd);
}

juce::AudioProcessorEditor* ChordTapProcessor::createEditor() { return new ChordTapEditor (*this); }

void ChordTapProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree t ("ChordTap");
    t.setProperty ("ui", uiState, nullptr);
    t.setProperty ("internal", internalSound->get(), nullptr);
    juce::MemoryOutputStream os (destData, false);
    t.writeToStream (os);
}

void ChordTapProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto t = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);
    if (! t.isValid()) return;
    uiState = t.getProperty ("ui").toString();
    *internalSound = (bool) t.getProperty ("internal", true);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChordTapProcessor(); }
