#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

namespace
{
constexpr float kCeiling = 0.98855f; // -0.1 dBFS

using Apvts = juce::AudioProcessorValueTreeState;

inline void accumMs (const float* L, const float* R, int n, double& ms, double coef)
{
    for (int i = 0; i < n; ++i)
        ms += coef * (0.5 * ((double) L[i] * L[i] + (double) R[i] * R[i]) - ms);
}
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout KabokoAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const auto f = [] (const char* id, const char* name, float lo, float hi, float step, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, step), def);
    };
    const auto b = [] (const char* id, const char* name, bool def)
    {
        return std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def);
    };

    layout.add (f ("inGain",   "Input",     -12.f,  12.f, 0.1f,  0.f));
    layout.add (f ("outGain",  "Output",    -12.f,  12.f, 0.1f,  0.f));
    layout.add (f ("amount",   "Amount",      0.f, 200.f, 1.f, 100.f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode",
                                                        StringArray { "Clean", "Balanced", "Bold" }, 1));
    layout.add (f ("low",      "Low",        -6.f,   6.f, 0.1f,  0.f));
    layout.add (f ("mid",      "Mid",        -6.f,   6.f, 0.1f,  0.f));
    layout.add (f ("high",     "High",       -6.f,   6.f, 0.1f,  0.f));
    layout.add (b ("toneOn",   "Tone EQ",    true));
    layout.add (f ("character","Character",  -6.f,   6.f, 0.1f,  0.f));
    layout.add (b ("charOn",   "Character On", true));
    layout.add (f ("limDrive", "Limiter",     0.f,  12.f, 0.1f,  2.5f));
    layout.add (b ("limOn",    "Limiter On", true));
    layout.add (b ("autoGain", "Auto Gain",  true));
    layout.add (b ("link",     "Link / Stereo", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "os", 1 }, "Oversampling",
                                                        StringArray { "1x", "2x", "4x" }, 1));
    layout.add (b ("mbOn",     "Multiband",  true));
    layout.add (b ("scExt",    "Sidechain Ext", false));
    layout.add (b ("bypass",   "Bypass",     false));
    return layout;
}

KabokoAudioProcessor::KabokoAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "KABOKO_STATE", createLayout())
{
    pIn = apvts.getRawParameterValue ("inGain");
    pOut = apvts.getRawParameterValue ("outGain");
    pAmount = apvts.getRawParameterValue ("amount");
    pMode = apvts.getRawParameterValue ("mode");
    pLow = apvts.getRawParameterValue ("low");
    pMid = apvts.getRawParameterValue ("mid");
    pHigh = apvts.getRawParameterValue ("high");
    pToneOn = apvts.getRawParameterValue ("toneOn");
    pChar = apvts.getRawParameterValue ("character");
    pCharOn = apvts.getRawParameterValue ("charOn");
    pLimDrive = apvts.getRawParameterValue ("limDrive");
    pLimOn = apvts.getRawParameterValue ("limOn");
    pAuto = apvts.getRawParameterValue ("autoGain");
    pLink = apvts.getRawParameterValue ("link");
    pOs = apvts.getRawParameterValue ("os");
    pMbOn = apvts.getRawParameterValue ("mbOn");
    pScExt = apvts.getRawParameterValue ("scExt");
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter ("bypass"));
    for (auto& g : mGr) g.store (0.0f);
}

bool KabokoAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo()
        || layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    const auto sc = layouts.getChannelSet (true, 1);
    return sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo();
}

//==============================================================================
void KabokoAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = juce::jmax (8000.0, sampleRate);
    maxBlock = juce::jmax (32, samplesPerBlock);

    oversamplers[0].reset();
    for (size_t i = 1; i < 3; ++i)
    {
        oversamplers[i] = std::make_unique<juce::dsp::Oversampling<float>> (
            2, i, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        oversamplers[i]->initProcessing ((size_t) maxBlock);
    }

    mb.prepare (sr);
    limiter.prepare (sr);
    sideHp[0].set (kaboko::makeHighpass (sr, 300.0, 0.70710678118));
    sideHp[0].reset();
    for (auto& c : tilt) for (auto& bq : c) bq.reset();
    for (auto& c : tone) for (auto& bq : c) bq.reset();

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
    bypassDelay.prepare (spec);
    bypassDelay.reset();

    lastTiltA = -1.0f; lastLow = lastMid = lastHigh = 1e9f;
    lastIn = juce::Decibels::decibelsToGain (pIn->load());
    lastOut = juce::Decibels::decibelsToGain (pOut->load());
    lastDrive = 1.0f;
    autoInMs = autoOutMs = 0.0;
    autoComp = 1.0f;
    inLevel = LevelState();
    outLevel = LevelState();
    satActive = false;

    osIndex = -1;
    latencyNow = -1;
    updateOversampling (juce::jlimit (0, 2, (int) pOs->load()));
}

void KabokoAudioProcessor::updateOversampling (int index)
{
    if (index == osIndex)
        return;

    osIndex = index;
    if (index > 0)
        oversamplers[(size_t) index]->reset();
    saturator.prepare (sr * (double) (1 << index));
    saturator.reset();

    const int osLat = index > 0 ? (int) std::lround (oversamplers[(size_t) index]->getLatencyInSamples()) : 0;
    const int total = osLat + limiter.getLatency();
    if (total != latencyNow)
    {
        latencyNow = total;
        setLatencySamples (total);
        bypassDelay.setDelay ((float) total);
    }
}

void KabokoAudioProcessor::updateTilt (float a)
{
    for (auto& c : tilt)
    {
        // fixed curve: +1.5 dB low shelf 60 Hz, +1 dB wide bell 2.5 kHz, +1.5 dB high shelf 12 kHz
        c[0].set (kaboko::makeLowShelf (sr, 60.0, 0.7071, 1.5 * a));
        c[1].set (kaboko::makePeak (sr, 2500.0, 0.4, 1.0 * a));
        c[2].set (kaboko::makeHighShelf (sr, 12000.0, 0.7071, 1.5 * a));
    }
    lastTiltA = a;
}

void KabokoAudioProcessor::updateTone (float lowDb, float midDb, float highDb)
{
    for (auto& c : tone)
    {
        c[0].set (kaboko::makeLowShelf (sr, 150.0, 0.7071, lowDb));
        c[1].set (kaboko::makePeak (sr, 650.0, 0.7, midDb));
        c[2].set (kaboko::makeHighShelf (sr, 10000.0, 0.7071, highDb));
    }
    lastLow = lowDb; lastMid = midDb; lastHigh = highDb;
}

void KabokoAudioProcessor::measure (const float* L, const float* R, int n, LevelState& s, double msCoef, float peakDecay,
                                    std::atomic<float>& aPeakL, std::atomic<float>& aPeakR,
                                    std::atomic<float>& aRmsL, std::atomic<float>& aRmsR)
{
    for (int i = 0; i < n; ++i)
    {
        s.peakL = juce::jmax (std::abs (L[i]), s.peakL * peakDecay);
        s.peakR = juce::jmax (std::abs (R[i]), s.peakR * peakDecay);
        s.msL += msCoef * ((double) L[i] * L[i] - s.msL);
        s.msR += msCoef * ((double) R[i] * R[i] - s.msR);
    }
    aPeakL.store (s.peakL);
    aPeakR.store (s.peakR);
    aRmsL.store ((float) std::sqrt (s.msL));
    aRmsR.store ((float) std::sqrt (s.msR));
}

//==============================================================================
void KabokoAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n <= 0 || getMainBusNumInputChannels() < 2 || n > maxBlock)
        return;

    auto main = getBusBuffer (buffer, true, 0);
    float* L = main.getWritePointer (0);
    float* R = main.getWritePointer (1);

    // ---- external side-chain (optional)
    const float* scL = nullptr;
    const float* scR = nullptr;
    if (pScExt->load() > 0.5f)
    {
        if (auto* scBus = getBus (true, 1); scBus != nullptr && scBus->isEnabled())
        {
            auto sc = getBusBuffer (buffer, true, 1);
            if (sc.getNumChannels() > 0)
            {
                scL = sc.getReadPointer (0);
                scR = sc.getNumChannels() > 1 ? sc.getReadPointer (1) : scL;
            }
        }
    }

    const float a = juce::jlimit (0.0f, 2.0f, pAmount->load() * 0.01f);
    const int mode = juce::jlimit (0, 2, (int) pMode->load());
    const float msCoef300 = (float) (1.0 - std::exp (-1.0 / (0.3 * sr)));
    const float peakDecay = (float) std::exp (-0.115129 * 30.0 / sr); // 30 dB/s

    // ---- input gain + metering
    const float inG = juce::Decibels::decibelsToGain (pIn->load());
    main.applyGainRamp (0, n, lastIn, inG);
    lastIn = inG;
    measure (L, R, n, inLevel, msCoef300, peakDecay, mInPeakL, mInPeakR, mInRmsL, mInRmsR);
    accumMs (L, R, n, autoInMs, 1.0 - std::exp (-1.0 / (0.4 * sr)));

    // ---- 2) fixed EQ curve (always on)
    if (lastTiltA < 0.0f)
        updateTilt (1.0f);
    for (int i = 0; i < n; ++i)
    {
        double l = L[i], r = R[i];
        for (int k = 0; k < 3; ++k) { l = tilt[0][(size_t) k].process (l); r = tilt[1][(size_t) k].process (r); }
        L[i] = (float) l; R[i] = (float) r;
    }

    // ---- user tone EQ (Low / Mid / High, 0 dB = neutral)
    if (pToneOn->load() > 0.5f)
    {
        const float lo = pLow->load(), mi = pMid->load(), hi = pHigh->load();
        if (lo != lastLow || mi != lastMid || hi != lastHigh)
            updateTone (lo, mi, hi);
        for (int i = 0; i < n; ++i)
        {
            double l = L[i], r = R[i];
            for (int k = 0; k < 3; ++k) { l = tone[0][(size_t) k].process (l); r = tone[1][(size_t) k].process (r); }
            L[i] = (float) l; R[i] = (float) r;
        }
    }

    // ---- 3) 3-band LR4 (120 Hz / 3.5 kHz) glue compression, 2:1, 15 ms / 100 ms, scaled by Amount
    mb.process (L, R, scL, scR, n, pLink->load() > 0.5f, pMbOn->load() > 0.5f, a);

    // ---- 4) asymmetric soft waveshaper (parallel, inside the oversampler)
    const bool charOn = pCharOn->load() > 0.5f;
    const bool satOn = charOn && a > 1.0e-4f;
    const float modeScale = mode == 0 ? 0.6f : (mode == 2 ? 1.5f : 1.0f);
    const float drive = 1.0f + 1.5f * a * modeScale;
    const float wet = juce::jmin (1.5f, 0.5f * a * juce::Decibels::decibelsToGain (pChar->load()));

    updateOversampling (juce::jlimit (0, 2, (int) pOs->load()));
    if (satOn && ! satActive)
        saturator.reset();
    satActive = satOn;

    if (osIndex == 0)
    {
        if (satOn)
        {
            float* ptrs[2] = { L, R };
            saturator.process (ptrs, 2, n, wet, drive);
        }
    }
    else
    {
        juce::dsp::AudioBlock<float> block (main);
        auto up = oversamplers[(size_t) osIndex]->processSamplesUp (block);
        if (satOn)
        {
            float* ptrs[2] = { up.getChannelPointer (0), up.getChannelPointer (1) };
            saturator.process (ptrs, 2, (int) up.getNumSamples(), wet, drive);
        }
        oversamplers[(size_t) osIndex]->processSamplesDown (block);
    }

    // ---- 5) Mid/Side widener: side above 300 Hz widened by 15% x Amount, below 300 Hz untouched
    {
        const float k = 0.15f * a;
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (L[i] + R[i]);
            const float s = 0.5f * (L[i] - R[i]);
            const float hp = (float) sideHp[0].process (s);
            const float so = s + hp * k;
            L[i] = m + so;
            R[i] = m - so;
        }
    }

    // ---- limiter (drive + look-ahead)
    const bool limOn = pLimOn->load() > 0.5f;
    const float dg = juce::Decibels::decibelsToGain (pLimDrive->load()); // drive stays on even when the brickwall is off
    main.applyGainRamp (0, n, lastDrive, dg);
    lastDrive = dg;
    limiter.process (L, R, n, kCeiling, limOn);

    // ---- auto gain (A/B loudness match) + output
    accumMs (L, R, n, autoOutMs, 1.0 - std::exp (-1.0 / (0.4 * sr)));
    float target = 1.0f;
    if (pAuto->load() > 0.5f && autoInMs > 1.0e-10 && autoOutMs > 1.0e-10)
        target = juce::jlimit (0.25f, 4.0f, (float) std::sqrt (autoInMs / autoOutMs));
    autoComp += (target - autoComp) * (float) (1.0 - std::exp (-(double) n / (0.3 * sr)));

    const float outG = juce::Decibels::decibelsToGain (pOut->load()) * autoComp;
    main.applyGainRamp (0, n, lastOut, outG);
    lastOut = outG;

    measure (L, R, n, outLevel, msCoef300, peakDecay, mOutPeakL, mOutPeakR, mOutRmsL, mOutRmsR);
    for (int b = 0; b < 3; ++b)
        mGr[b].store (mb.getGr (b));
    mLimGr.store (limiter.getGainReductionDb());
}

void KabokoAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    if (getMainBusNumInputChannels() < 2)
        return;
    auto main = getBusBuffer (buffer, true, 0);
    juce::dsp::AudioBlock<float> block (main);
    juce::dsp::ProcessContextReplacing<float> ctx (block);
    bypassDelay.process (ctx);
}

KabokoAudioProcessor::Meters KabokoAudioProcessor::getMeters() const noexcept
{
    Meters m;
    m.inPeakL = mInPeakL.load();   m.inPeakR = mInPeakR.load();
    m.inRmsL = mInRmsL.load();     m.inRmsR = mInRmsR.load();
    m.outPeakL = mOutPeakL.load(); m.outPeakR = mOutPeakR.load();
    m.outRmsL = mOutRmsL.load();   m.outRmsR = mOutRmsR.load();
    m.grLow = mGr[0].load(); m.grMid = mGr[1].load(); m.grHigh = mGr[2].load();
    m.limGr = mLimGr.load();
    return m;
}

//==============================================================================
void KabokoAudioProcessor::applyPreset (int index)
{
    const auto& list = kaboko::getPresets();
    presetIndex = juce::jlimit (0, (int) list.size() - 1, index);
    const auto& p = list[(size_t) presetIndex];

    const auto set = [this] (const char* id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };
    set ("inGain", p.inGain);
    set ("outGain", p.outGain);
    set ("amount", p.amount);
    set ("mode", (float) p.mode);
    set ("low", p.low);
    set ("mid", p.mid);
    set ("high", p.high);
    set ("character", p.character);
    set ("limDrive", p.limDrive);
}

void KabokoAudioProcessor::switchSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == currentSlot)
        return;

    slotState[currentSlot] = apvts.copyState();
    if (slot == 1 && ! slotBUsed)
    {
        slotBUsed = true;
        slotState[1] = slotState[0].createCopy();
    }
    currentSlot = slot;
    apvts.replaceState (slotState[slot].createCopy());
}

//==============================================================================
void KabokoAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presetIndex, nullptr);
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void KabokoAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto vt = juce::ValueTree::fromXml (*xml);
        presetIndex = juce::jlimit (0, (int) kaboko::getPresets().size() - 1, (int) vt.getProperty ("preset", 0));
        apvts.replaceState (vt);
    }
}

juce::AudioProcessorEditor* KabokoAudioProcessor::createEditor()
{
    return new KabokoAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KabokoAudioProcessor();
}
