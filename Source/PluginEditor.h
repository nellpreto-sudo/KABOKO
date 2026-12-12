#pragma once

#include "PluginProcessor.h"
#include <vector>

namespace kui
{
const juce::Colour bgOuter  (0xff05080a);
const juce::Colour frameTop (0xff161c21);
const juce::Colour frameBot (0xff0d1216);
const juce::Colour panel    (0xff0b1115);
const juce::Colour line     (0xff17242b);
const juce::Colour green    (0xff2ee6a8);
const juce::Colour greenDim (0xff1b6b58);
const juce::Colour text     (0xffd3e2ea);
const juce::Colour dim      (0xff66798a);
const juce::Colour blueLbl  (0xff9cc8f0);
const juce::Colour segOff   (0xff141d22);
const juce::Colour segMuted (0xff5f7f88);

juce::String spaced (const juce::String& s);
float dbToFrac (float db);
}

//==============================================================================
class KabokoLnF : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

class KnobSlider : public juce::Slider
{
public:
    KnobSlider() : juce::Slider (juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox) {}
    void mouseDown (const juce::MouseEvent& e) override
    {
        setMouseDragSensitivity (e.mods.isShiftDown() ? 1600 : 250);
        juce::Slider::mouseDown (e);
    }
};

//==============================================================================
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
          const juce::String& title, const juce::String& suffix, bool bipolar, bool big);
    void resized() override;
    void paint (juce::Graphics&) override;

    KnobSlider slider;

private:
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    juce::String title, suffix;
    bool isBig;
};

class PillButton : public juce::Button
{
public:
    PillButton (const juce::String& text, bool led, bool filled = false, float corner = -1.0f)
        : juce::Button (text), label (text), showLed (led), isFilled (filled), cornerSize (corner) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void setLabel (const juce::String& t) { if (label != t) { label = t; repaint(); } }
    juce::String label;
    bool showLed, isFilled;
    float cornerSize;
};

class AbSwitch : public juce::Component
{
public:
    std::function<void (int)> onSelect;
    void setSlot (int s) { if (slot != s) { slot = s; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override;
private:
    int slot = 0;
};

class LevelMeter : public juce::Component
{
public:
    LevelMeter (const juce::String& t, float rmsLo, float rmsHi, float pkLo, float pkHi, bool labelsOnRight);
    void setLevels (float pkL, float pkR, float rmsL, float rmsR);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { holdL = holdR = dispL = dispR = -100.0f; }
    float getRmsDb() const noexcept { return juce::jmax (rmsDbL, rmsDbR); }
    float getPeakHoldDb() const noexcept { return juce::jmax (holdL, holdR); }
private:
    juce::String title;
    float rLo, rHi, pLo, pHi;
    bool labelsRight;
    float pkDbL = -100.f, pkDbR = -100.f, rmsDbL = -100.f, rmsDbR = -100.f;
    float holdL = -100.f, holdR = -100.f, dispL = -100.f, dispR = -100.f;
    double holdTimeL = 0.0, holdTimeR = 0.0, lastNumMs = 0.0;
};

class GrMeter : public juce::Component
{
public:
    void setValues (float lo, float mi, float hi);
    // Fixed target windows (dB of gain reduction) per band, index 0 = low, 1 = mid, 2 = high.
    static float targetLo (int band) noexcept { static const float t[3] = { 1.5f, 1.5f, 0.3f }; return t[band]; }
    static float targetHi (int band) noexcept { static const float t[3] = { 2.5f, 3.5f, 1.0f }; return t[band]; }
    bool allInTarget() const noexcept
    {
        for (int b = 0; b < 3; ++b)
            if (ds[b] < targetLo (b) || ds[b] > targetHi (b)) return false;
        return true;
    }
    void paint (juce::Graphics&) override;
private:
    float v[3] = { 0, 0, 0 };     // raw
    float ds[3] = { 0, 0, 0 };    // smoothed, drives the marker
    float disp[3] = { 0, 0, 0 };  // slow, drives the numbers
    double lastNumMs = 0.0;
};

//==============================================================================
class KabokoAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KabokoAudioProcessorEditor (KabokoAudioProcessor&);
    ~KabokoAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void setChoiceParam (const char* id, int index);
    juce::Rectangle<int> scaled (float x, float y, float w, float h) const;
    float scale() const noexcept { return (float) getWidth() / 1046.0f; }

    using BtnAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    KabokoAudioProcessor& proc;
    KabokoLnF lnf;

    Knob inK, outK, lowK, midK, highK, charK, limK, amountK;
    PillButton linkBtn { "LINK / STEREO", true };
    PillButton charBtn { "CHARACTER", true };
    PillButton toneBtn { "TONE EQ", false };
    PillButton limBtn { "LIMITER", true };
    PillButton autoBtn { "AUTO", true };
    PillButton mbBtn { "MULTIBAND", true };
    PillButton scBtn { "SC INT", false };
    PillButton osBtn { "OS 2X", false };
    PillButton activeBtn { "ACTIVE", false, true };
    PillButton prevBtn { "<", false, false, 6.0f };
    PillButton nextBtn { ">", false, false, 6.0f };
    AbSwitch abSwitch;
    LevelMeter inMeter, outMeter;
    GrMeter grMeter;

    std::unique_ptr<BtnAtt> aLink, aChar, aTone, aLim, aAuto, aMb, aSc;
    std::vector<juce::Point<float>> stars;
    float limGrDb = 0.0f, limGrDisp = 0.0f;
    bool sweetRms = false, sweetPeak = false, sweetGr = false;
    double lastSweetMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KabokoAudioProcessorEditor)
};
