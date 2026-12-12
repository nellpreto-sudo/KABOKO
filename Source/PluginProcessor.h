#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <memory>
#include "DSP.h"

class KabokoAudioProcessor : public juce::AudioProcessor
{
public:
    KabokoAudioProcessor();
    ~KabokoAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "KABOKO"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    // ---- UI helpers
    void applyPreset (int index);
    int getPresetIndex() const noexcept { return presetIndex; }
    void switchSlot (int slot);
    int getSlot() const noexcept { return currentSlot; }

    struct Meters
    {
        float inPeakL, inPeakR, inRmsL, inRmsR;
        float outPeakL, outPeakR, outRmsL, outRmsR;
        float grLow, grMid, grHigh, limGr;
    };
    Meters getMeters() const noexcept;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    struct LevelState
    {
        double msL = 0.0, msR = 0.0;
        float peakL = 0.0f, peakR = 0.0f;
    };
    void measure (const float* L, const float* R, int n, LevelState& s, double msCoef, float peakDecay,
                  std::atomic<float>& aPeakL, std::atomic<float>& aPeakR,
                  std::atomic<float>& aRmsL, std::atomic<float>& aRmsR);
    void updateTilt (float a);
    void updateTone (float lowDb, float midDb, float highDb);
    void updateOversampling (int index);

    // parameter pointers
    std::atomic<float> *pIn, *pOut, *pAmount, *pMode, *pLow, *pMid, *pHigh, *pToneOn, *pChar, *pCharOn,
                       *pLimDrive, *pLimOn, *pAuto, *pLink, *pOs, *pMbOn, *pScExt;
    juce::AudioParameterBool* bypassParam = nullptr;

    double sr = 44100.0;
    int maxBlock = 512;
    float lastIn = 1.0f, lastOut = 1.0f;

    // tilt + tone EQ
    std::array<std::array<kaboko::Biquad, 3>, 2> tilt;
    std::array<std::array<kaboko::Biquad, 3>, 2> tone;
    float lastTiltA = -1.0f, lastLow = 1e9f, lastMid = 1e9f, lastHigh = 1e9f;

    // widener
    std::array<kaboko::Biquad, 1> sideHp;

    // oversampling + saturator
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 3> oversamplers;
    int osIndex = -1;
    kaboko::Saturator saturator;

    kaboko::MultibandComp mb;
    kaboko::Limiter limiter;
    bool satActive = false;
    float lastDrive = 1.0f;

    // auto gain
    double autoInMs = 0.0, autoOutMs = 0.0;
    float autoComp = 1.0f;

    // bypass delay (latency-matched)
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> bypassDelay { 16384 };

    // metering
    LevelState inLevel, outLevel;
    std::atomic<float> mInPeakL { 0 }, mInPeakR { 0 }, mInRmsL { 0 }, mInRmsR { 0 };
    std::atomic<float> mOutPeakL { 0 }, mOutPeakR { 0 }, mOutRmsL { 0 }, mOutRmsR { 0 };
    std::atomic<float> mGr[3];
    std::atomic<float> mLimGr { 0 };

    // presets / A-B
    int presetIndex = 0;
    int currentSlot = 0;
    bool slotBUsed = false;
    juce::ValueTree slotState[2];

    int latencyNow = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KabokoAudioProcessor)
};
