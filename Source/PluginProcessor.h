#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>

// 画面(JS)から届く1音
struct NoteEvent
{
    int note = 60;
    int vel = 100;
    double when = 0;  // 秒後
    double dur = 0.5; // 秒
    int64_t base = 0; // 受け取った時点のサンプル位置
};

class ChordTapProcessor : public juce::AudioProcessor
{
public:
    ChordTapProcessor();
    ~ChordTapProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "ChordTap"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- 画面から呼ぶ（メッセージスレッド） ----
    void pushNote (const NoteEvent& e);
    void allNotesOff() { allOffRequest.store (true); }

    // ループ再生（画面が隠れても本体で鳴らし続ける）
    struct LoopEv { double t, d; int note, vel; }; // 拍
    void setLoop (std::vector<LoopEv> evs, double beats, double bpm, bool restart);
    void stopLoop();
    bool isLooping() const { return looping.load(); }
    double getLoopPos() const { return uiPos.load(); }

    juce::String uiState;           // 画面の設定(JSON)
    juce::AudioParameterBool* internalSound = nullptr;

private:
    struct Pending
    {
        int64_t start, end;
        int note, vel;
        bool on;
    };

    juce::AbstractFifo fifo { 1024 };
    std::array<NoteEvent, 1024> fifoData;
    std::vector<Pending> pending;
    std::array<int, 128> noteCount {};
    std::atomic<int64_t> samplePos { 0 };
    std::atomic<bool> allOffRequest { false };
    double sr = 44100.0;

    juce::SpinLock loopLock;
    std::vector<LoopEv> loopEvs, loopIncoming;
    double loopBeats = 4, loopBpm = 120, posBeats = 0;
    bool loopDirty = false, loopRestart = false;
    std::atomic<bool> looping { false }, stopRequest { false };
    std::atomic<double> uiPos { 0 };

    juce::Synthesiser synth;
    juce::Reverb reverb;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordTapProcessor)
};
