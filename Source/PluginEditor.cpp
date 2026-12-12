#include "PluginEditor.h"
#include "Presets.h"

namespace
{
juce::Font fnt (float size, int style = juce::Font::plain)
{
    return juce::Font (juce::FontOptions (size, style));
}

juce::Point<float> polar (juce::Point<float> c, float r, float angle)
{
    return { c.x + r * std::sin (angle), c.y - r * std::cos (angle) };
}

juce::String fmtDb (float db)
{
    if (db < -99.0f) return "-inf";
    return juce::String (db, 1);
}
}

namespace kui
{
juce::String spaced (const juce::String& s)
{
    juce::String out;
    for (int i = 0; i < s.length(); ++i)
    {
        if (s[i] == ' ')
        {
            out << "  ";
            continue;
        }
        out << s.substring (i, i + 1);
        if (i + 1 < s.length() && s[i + 1] != ' ')
            out << juce::String::fromUTF8 ("\xE2\x80\x89"); // thin space
    }
    return out;
}

float dbToFrac (float db)
{
    static const float labels[9] = { 0.f, -3.f, -6.f, -12.f, -18.f, -24.f, -36.f, -48.f, -60.f };
    if (db >= 0.0f) return 0.0f;
    if (db <= -60.0f) return 1.0f;
    for (int i = 0; i < 8; ++i)
        if (db <= labels[i] && db > labels[i + 1])
            return ((float) i + (labels[i] - db) / (labels[i] - labels[i + 1])) / 8.0f;
    return 1.0f;
}
}

//==============================================================================
void KabokoLnF::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                  float startAngle, float endAngle, juce::Slider& s)
{
    const bool big = (bool) s.getProperties()["big"];
    const bool bip = (bool) s.getProperties()["bipolar"];
    const juce::Rectangle<float> b ((float) x, (float) y, (float) w, (float) h);
    const auto c = b.getCentre();
    const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const float bodyR = R * (big ? 0.75f : 0.70f);
    const float ringR = R * (big ? 0.93f : 0.95f);
    const float ang = startAngle + pos * (endAngle - startAngle);

    // glow behind the big knob
    if (big)
    {
        juce::ColourGradient glow (kui::green.withAlpha (0.10f + 0.10f * pos), c.x, c.y,
                                   juce::Colours::transparentBlack, c.x, c.y - R, true);
        g.setGradientFill (glow);
        g.fillEllipse (b);
    }

    // dotted ring
    const int N = big ? 45 : 25;
    const float dotR = big ? 2.0f : 1.25f;
    for (int i = 0; i < N; ++i)
    {
        const float t = (float) i / (float) (N - 1);
        const auto p = polar (c, ringR, startAngle + t * (endAngle - startAngle));
        bool lit;
        if (bip) lit = t >= juce::jmin (0.5f, pos) - 0.001f && t <= juce::jmax (0.5f, pos) + 0.001f;
        else     lit = t <= pos + 0.001f;
        g.setColour (lit ? kui::green : juce::Colour (0xff22303a));
        g.fillEllipse (p.x - dotR, p.y - dotR, dotR * 2.0f, dotR * 2.0f);
    }

    // shadow + silver body
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (c.x - bodyR - 1.0f, c.y - bodyR + 2.0f, bodyR * 2.0f + 2.0f, bodyR * 2.0f + 2.0f);

    juce::ColourGradient body (juce::Colour (0xfff4f5f7), c.x - bodyR * 0.4f, c.y - bodyR * 0.6f,
                               juce::Colour (0xff6a6e76), c.x + bodyR * 0.5f, c.y + bodyR, true);
    g.setGradientFill (body);
    g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);

    // brushed-metal texture
    if (big)
    {
        for (int k = 0; k < 90; ++k)
        {
            const float a = (float) k * juce::MathConstants<float>::twoPi / 90.0f;
            g.setColour (juce::Colours::white.withAlpha ((k % 2) ? 0.10f : 0.03f));
            const auto p0 = polar (c, bodyR * 0.04f, a), p1 = polar (c, bodyR * 0.97f, a);
            g.drawLine (p0.x, p0.y, p1.x, p1.y, 1.0f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.drawEllipse (c.x - bodyR * 0.72f, c.y - bodyR * 0.72f, bodyR * 1.44f, bodyR * 1.44f, 1.0f);
    }
    else
    {
        g.setColour (juce::Colours::black.withAlpha (0.12f));
        g.drawEllipse (c.x - bodyR * 0.62f, c.y - bodyR * 0.62f, bodyR * 1.24f, bodyR * 1.24f, 1.0f);
    }
    g.setColour (juce::Colour (0xff23282d));
    g.drawEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.2f);

    // indicator
    const auto i0 = polar (c, bodyR * (big ? 0.52f : 0.30f), ang);
    const auto i1 = polar (c, bodyR * 0.90f, ang);
    g.setColour (juce::Colour (0xff12161a));
    g.drawLine (i0.x, i0.y, i1.x, i1.y, big ? 3.0f : 2.0f);
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
            const juce::String& t, const juce::String& suf, bool bipolar, bool big)
    : attachment (state, paramId, slider), title (t), suffix (suf), isBig (big)
{
    addAndMakeVisible (slider);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f, true);
    slider.getProperties().set ("bipolar", bipolar);
    slider.getProperties().set ("big", big);
    slider.setMouseDragSensitivity (250);
    if (auto* p = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    slider.onValueChange = [this] { repaint(); };
}

void Knob::resized()
{
    if (isBig)
        slider.setBounds (getLocalBounds());
    else
        slider.setBounds ((getWidth() - 64 * getWidth() / 100) / 2, 0, 64 * getWidth() / 100, 64 * getWidth() / 100);
}

void Knob::paint (juce::Graphics& g)
{
    if (isBig)
        return;

    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / 100.0f));
    g.setColour (kui::text);
    g.setFont (fnt (10.5f, juce::Font::bold));
    g.drawText (kui::spaced (title), juce::Rectangle<float> (0.0f, 69.0f, 100.0f, 14.0f), juce::Justification::centred);

    const double v = slider.getValue();
    juce::String vs = (v > 0.05 && (bool) slider.getProperties()["bipolar"]) ? "+" : "";
    vs << juce::String (v, 1) << " " << suffix;
    g.setColour (kui::green);
    g.setFont (fnt (10.0f, juce::Font::bold));
    g.drawText (vs, juce::Rectangle<float> (0.0f, 83.0f, 100.0f, 14.0f), juce::Justification::centred);
}

//==============================================================================
void PillButton::paintButton (juce::Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float corner = cornerSize >= 0.0f ? cornerSize : r.getHeight() * 0.5f;
    const bool on = getToggleState();

    if (isFilled && on)
    {
        g.setColour (kui::green);
        g.fillRoundedRectangle (r, corner);
        g.setColour (juce::Colour (0xff04110d));
    }
    else
    {
        g.setColour (juce::Colour (0xff0f171c).withAlpha (over ? 1.0f : 0.8f));
        g.fillRoundedRectangle (r, corner);
        g.setColour (on || ! (showLed || isFilled) ? kui::green.withAlpha (on ? 1.0f : 0.55f) : kui::greenDim);
        g.drawRoundedRectangle (r, corner, 1.2f);
        g.setColour (on || ! (showLed || isFilled) ? kui::green : kui::dim);
    }

    const float fs = juce::jlimit (8.0f, 14.0f, r.getHeight() * 0.42f);
    g.setFont (fnt (fs, juce::Font::bold));
    auto textR = r;
    if (showLed)
    {
        const float d = r.getHeight() * 0.26f;
        const float cx = r.getX() + r.getHeight() * 0.62f, cy = r.getCentreY();
        g.setColour (on ? kui::green : juce::Colour (0xff2b3a42));
        g.fillEllipse (cx - d * 0.5f, cy - d * 0.5f, d, d);
        textR.removeFromLeft (r.getHeight() * 0.9f);
        g.setColour (on ? kui::text : kui::dim);
    }
    g.drawText (cornerSize >= 0.0f ? label : kui::spaced (label), textR, juce::Justification::centred);
}

//==============================================================================
void AbSwitch::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / 58.0f, (float) getHeight() / 28.0f));
    const juce::Rectangle<float> r (0.5f, 0.5f, 57.0f, 27.0f);
    g.setColour (juce::Colour (0xff0f171c));
    g.fillRoundedRectangle (r, 14.0f);
    g.setColour (kui::greenDim);
    g.drawRoundedRectangle (r, 14.0f, 1.0f);

    const juce::Rectangle<float> a (2.5f, 2.5f, 26.0f, 23.0f), b (29.5f, 2.5f, 26.0f, 23.0f);
    g.setColour (kui::green);
    g.fillRoundedRectangle (slot == 0 ? a : b, 11.5f);
    g.setFont (fnt (12.0f, juce::Font::bold));
    g.setColour (slot == 0 ? juce::Colour (0xff04110d) : kui::dim);
    g.drawText ("A", a, juce::Justification::centred);
    g.setColour (slot == 1 ? juce::Colour (0xff04110d) : kui::dim);
    g.drawText ("B", b, juce::Justification::centred);
}

void AbSwitch::mouseDown (const juce::MouseEvent& e)
{
    const int s = e.x < getWidth() / 2 ? 0 : 1;
    if (onSelect) onSelect (s);
}

//==============================================================================
LevelMeter::LevelMeter (const juce::String& t, float rmsLo, float rmsHi, float pkLo, float pkHi, bool labelsOnRight)
    : title (t), rLo (rmsLo), rHi (rmsHi), pLo (pkLo), pHi (pkHi), labelsRight (labelsOnRight)
{
}

void LevelMeter::setLevels (float pkL, float pkR, float rmsL, float rmsR)
{
    pkDbL = juce::Decibels::gainToDecibels (pkL, -100.0f);
    pkDbR = juce::Decibels::gainToDecibels (pkR, -100.0f);
    rmsDbL = juce::Decibels::gainToDecibels (rmsL, -100.0f);
    rmsDbR = juce::Decibels::gainToDecibels (rmsR, -100.0f);

    const double now = juce::Time::getMillisecondCounterHiRes();
    if (pkDbL > holdL || now - holdTimeL > 2500.0) { holdL = pkDbL; holdTimeL = now; }
    if (pkDbR > holdR || now - holdTimeR > 2500.0) { holdR = pkDbR; holdTimeR = now; }
    if (now - lastNumMs > 350.0) { dispL = holdL; dispR = holdR; lastNumMs = now; }   // numbers update slowly
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / 90.0f, (float) getHeight() / 290.0f));

    g.setColour (kui::text);
    g.setFont (fnt (12.0f, juce::Font::bold));
    g.drawText (kui::spaced (title), juce::Rectangle<float> (0.0f, 0.0f, 90.0f, 16.0f), juce::Justification::centred);

    g.setColour (kui::green);
    g.setFont (fnt (10.0f, juce::Font::bold));
    g.drawText (fmtDb (dispL), juce::Rectangle<float> (0.0f, 20.0f, 45.0f, 14.0f), juce::Justification::centred);
    g.drawText (fmtDb (dispR), juce::Rectangle<float> (45.0f, 20.0f, 45.0f, 14.0f), juce::Justification::centred);

    const juce::Rectangle<float> box (labelsRight ? 0.0f : 37.0f, 38.0f, 53.0f, 230.0f);
    g.setColour (juce::Colour (0xff0a1014));
    g.fillRoundedRectangle (box, 6.0f);
    g.setColour (kui::line);
    g.drawRoundedRectangle (box, 6.0f, 1.0f);

    const float top = box.getY() + 5.0f, innerH = box.getHeight() - 10.0f;

    // scale labels
    static const char* labels[9] = { "0", "-3", "-6", "-12", "-18", "-24", "-36", "-48", "-60" };
    g.setColour (kui::dim);
    g.setFont (fnt (9.0f));
    for (int i = 0; i < 9; ++i)
    {
        const float y = top + (float) i / 8.0f * innerH;
        const juce::Rectangle<float> r (labelsRight ? box.getRight() + 4.0f : 0.0f, y - 6.0f, 32.0f, 12.0f);
        g.drawText (labels[i], r, labelsRight ? juce::Justification::centredLeft : juce::Justification::centredRight);
    }
    g.drawText (juce::String::fromUTF8 ("-\xE2\x88\x9E"),
                juce::Rectangle<float> (box.getX(), box.getBottom() + 2.0f, box.getWidth(), 12.0f), juce::Justification::centred);

    // target zones
    {
        const float y0 = top + kui::dbToFrac (rHi) * innerH, y1 = top + kui::dbToFrac (rLo) * innerH;
        g.setColour (kui::green.withAlpha (0.06f));
        g.fillRect (box.getX() + 2.0f, y0, box.getWidth() - 4.0f, y1 - y0);
        const float p0 = top + kui::dbToFrac (pHi) * innerH, p1 = top + kui::dbToFrac (pLo) * innerH;
        g.setColour (kui::green.withAlpha (0.14f));
        g.fillRect (box.getX() + 2.0f, p0, box.getWidth() - 4.0f, p1 - p0);
        // green target brackets [ ] around the peak zone and the RMS zone
        const auto bracket = [&] (float ya, float yb)
        {
            const float xa = box.getX() + 1.5f, xb = box.getRight() - 1.5f, c = 4.0f;
            juce::Path br;
            br.startNewSubPath (xa + c, ya); br.lineTo (xa, ya); br.lineTo (xa, yb); br.lineTo (xa + c, yb);
            br.startNewSubPath (xb - c, ya); br.lineTo (xb, ya); br.lineTo (xb, yb); br.lineTo (xb - c, yb);
            g.setColour (kui::green);
            g.strokePath (br, juce::PathStrokeType (1.4f));
        };
        bracket (p0, p1);
        bracket (y0, y1);
    }

    // segments
    const int NSEG = 24;
    const float segH = innerH / (float) NSEG;
    const float colX[2] = { box.getX() + 11.0f, box.getX() + 29.0f };
    const float rms[2] = { rmsDbL, rmsDbR }, pk[2] = { pkDbL, pkDbR };
    for (int c = 0; c < 2; ++c)
    {
        const float fr = kui::dbToFrac (rms[c]);
        const float fp = kui::dbToFrac (pk[c]);
        const int peakSeg = juce::jlimit (0, NSEG - 1, (int) (fp * (float) NSEG));
        const bool rmsIn = rms[c] >= rLo && rms[c] <= rHi;
        const bool pkIn = pk[c] >= pLo && pk[c] <= pHi;
        for (int k = 0; k < NSEG; ++k)
        {
            const float cf = ((float) k + 0.5f) / (float) NSEG;
            const juce::Rectangle<float> seg (colX[c], top + (float) k * segH + 0.8f, 13.0f, segH - 1.6f);
            const bool lit = rms[c] > -60.0f && cf >= fr;
            const bool isPeak = pk[c] > -60.0f && k == peakSeg;
            if (isPeak)
                g.setColour (pkIn ? kui::green : kui::text.withAlpha (0.75f));
            else if (lit)
                g.setColour (rmsIn ? kui::green : kui::segMuted);
            else
                g.setColour (kui::segOff);
            g.fillRoundedRectangle (seg, 1.5f);
        }
    }
}

//==============================================================================
void GrMeter::setValues (float lo, float mi, float hi)
{
    v[0] = lo; v[1] = mi; v[2] = hi;
    const double now = juce::Time::getMillisecondCounterHiRes();
    const bool slow = now - lastNumMs > 350.0;
    for (int b = 0; b < 3; ++b)
    {
        const float target = juce::jlimit (0.0f, 6.0f, v[b]);
        ds[b] += (target - ds[b]) * (target > ds[b] ? 0.25f : 0.08f);   // smooth marker
        if (slow) disp[b] = ds[b];
    }
    if (slow) lastNumMs = now;
    repaint();
}

void GrMeter::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / 118.0f, (float) getHeight() / 106.0f));
    const juce::Rectangle<float> r (0.5f, 0.5f, 117.0f, 105.0f);
    g.setColour (juce::Colour (0xff0a1014));
    g.fillRoundedRectangle (r, 9.0f);
    g.setColour (kui::line);
    g.drawRoundedRectangle (r, 9.0f, 1.0f);

    // God-style rows: HIGH / MID / LOW from top to bottom, GR grows from right (0 dB) to left (-6 dB).
    static const int bandOfRow[3] = { 2, 1, 0 };
    static const char* names[3] = { "LOW", "MID", "HIGH" };
    const float x0 = 82.0f, pxPerDb = 7.5f;                 // 0 dB at x = 82, 6 dB at x = 37
    for (int row = 0; row < 3; ++row)
    {
        const int b = bandOfRow[row];
        const float cy = 22.0f + 30.0f * (float) row;

        g.setColour (b == 2 ? kui::text : kui::blueLbl);
        g.setFont (fnt (9.0f, juce::Font::bold));
        g.drawText (kui::spaced (names[b]), juce::Rectangle<float> (6.0f, cy - 7.0f, 36.0f, 14.0f), juce::Justification::centredLeft);

        // track + ticks every dB
        g.setColour (kui::segOff);
        g.fillRect (x0 - 6.0f * pxPerDb, cy - 0.5f, 6.0f * pxPerDb, 1.0f);
        for (int k = 0; k <= 6; ++k)
            g.fillRect (x0 - (float) k * pxPerDb - 0.4f, cy - 3.0f, 0.8f, 6.0f);

        // fixed target bracket [ ]
        const float bx0 = x0 - targetHi (b) * pxPerDb, bx1 = x0 - targetLo (b) * pxPerDb;
        const float by0 = cy - 8.0f, by1 = cy + 8.0f, c = 3.5f;
        juce::Path br;
        br.startNewSubPath (bx0 + c, by0); br.lineTo (bx0, by0); br.lineTo (bx0, by1); br.lineTo (bx0 + c, by1);
        br.startNewSubPath (bx1 - c, by0); br.lineTo (bx1, by0); br.lineTo (bx1, by1); br.lineTo (bx1 - c, by1);
        g.setColour (kui::green);
        g.strokePath (br, juce::PathStrokeType (1.4f));

        // soft trail from 0 dB to the marker, then the white marker
        const float gr = ds[b];
        const float xm = x0 - gr * pxPerDb;
        const bool inZone = gr >= targetLo (b) && gr <= targetHi (b);
        if (gr > 0.05f)
        {
            g.setColour (kui::segMuted.withAlpha (0.35f));
            g.fillRect (xm, cy - 1.5f, x0 - xm, 3.0f);
        }
        g.setColour (inZone ? kui::green : juce::Colours::white.withAlpha (0.92f));
        g.fillRoundedRectangle (xm - 1.0f, cy - 6.0f, 2.0f, 12.0f, 1.0f);

        g.setColour (kui::green);
        g.setFont (fnt (10.0f, juce::Font::bold));
        g.drawText (disp[b] < 0.05f ? juce::String ("0.0") : "-" + juce::String (disp[b], 1),
                    juce::Rectangle<float> (x0 + 5.0f, cy - 7.0f, 27.0f, 14.0f), juce::Justification::centredRight);
    }
}

//==============================================================================
KabokoAudioProcessorEditor::KabokoAudioProcessorEditor (KabokoAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p),
      inK (p.apvts, "inGain", "INPUT", "dB", false, false),
      outK (p.apvts, "outGain", "OUTPUT", "dB", false, false),
      lowK (p.apvts, "low", "LOW", "dB", true, false),
      midK (p.apvts, "mid", "MID", "dB", true, false),
      highK (p.apvts, "high", "HIGH", "dB", true, false),
      charK (p.apvts, "character", "CHARACTER", "dB", true, false),
      limK (p.apvts, "limDrive", "LIMITER", "dB", false, false),
      amountK (p.apvts, "amount", "AMOUNT", "%", false, true),
      inMeter ("INPUT", -18.0f, -14.0f, -9.0f, -5.0f, true),
      outMeter ("OUTPUT", -14.0f, -9.0f, -5.0f, -2.0f, false)
{
    setSize (1046, 620);
    setResizable (true, true);
    setResizeLimits (784, 465, 1569, 930);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (1046.0 / 620.0);

    for (Knob* k : { &inK, &outK, &lowK, &midK, &highK, &charK, &limK, &amountK })
    {
        k->slider.setLookAndFeel (&lnf);
        addAndMakeVisible (*k);
    }

    for (PillButton* b : { &linkBtn, &charBtn, &toneBtn, &limBtn, &autoBtn, &mbBtn, &scBtn })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (*b);
    }
    for (PillButton* b : { &osBtn, &activeBtn, &prevBtn, &nextBtn })
        addAndMakeVisible (*b);

    aLink = std::make_unique<BtnAtt> (proc.apvts, "link", linkBtn);
    aChar = std::make_unique<BtnAtt> (proc.apvts, "charOn", charBtn);
    aTone = std::make_unique<BtnAtt> (proc.apvts, "toneOn", toneBtn);
    aLim  = std::make_unique<BtnAtt> (proc.apvts, "limOn", limBtn);
    aAuto = std::make_unique<BtnAtt> (proc.apvts, "autoGain", autoBtn);
    aMb   = std::make_unique<BtnAtt> (proc.apvts, "mbOn", mbBtn);
    aSc   = std::make_unique<BtnAtt> (proc.apvts, "scExt", scBtn);

    osBtn.onClick = [this]
    {
        const int cur = juce::jlimit (0, 2, (int) proc.apvts.getRawParameterValue ("os")->load());
        setChoiceParam ("os", (cur + 1) % 3);
    };
    activeBtn.onClick = [this]
    {
        if (auto* prm = proc.apvts.getParameter ("bypass"))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
            prm->endChangeGesture();
        }
    };
    prevBtn.onClick = [this] { proc.applyPreset ((proc.getPresetIndex() + (int) kaboko::getPresets().size() - 1) % (int) kaboko::getPresets().size()); repaint(); };
    nextBtn.onClick = [this] { proc.applyPreset ((proc.getPresetIndex() + 1) % (int) kaboko::getPresets().size()); repaint(); };

    addAndMakeVisible (abSwitch);
    abSwitch.setSlot (proc.getSlot());
    abSwitch.onSelect = [this] (int s) { proc.switchSlot (s); abSwitch.setSlot (proc.getSlot()); };

    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);
    addAndMakeVisible (grMeter);

    juce::Random rnd (808);
    for (int i = 0; i < 16; ++i)
        stars.push_back ({ 392.0f + rnd.nextFloat() * 260.0f, 270.0f + rnd.nextFloat() * 235.0f });

    startTimerHz (30);
    timerCallback();
}

KabokoAudioProcessorEditor::~KabokoAudioProcessorEditor()
{
    stopTimer();
    for (Knob* k : { &inK, &outK, &lowK, &midK, &highK, &charK, &limK, &amountK })
        k->slider.setLookAndFeel (nullptr);
}

void KabokoAudioProcessorEditor::setChoiceParam (const char* id, int index)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) index));
        prm->endChangeGesture();
    }
}

juce::Rectangle<int> KabokoAudioProcessorEditor::scaled (float x, float y, float w, float h) const
{
    const float s = scale();
    return { (int) std::lround (x * s), (int) std::lround (y * s), (int) std::lround (w * s), (int) std::lround (h * s) };
}

void KabokoAudioProcessorEditor::resized()
{
    inK.setBounds (scaled (65, 390, 100, 98));
    outK.setBounds (scaled (876, 390, 100, 98));
    lowK.setBounds (scaled (233, 109, 100, 98));
    midK.setBounds (scaled (472, 95, 100, 98));
    highK.setBounds (scaled (710, 109, 100, 98));
    charK.setBounds (scaled (234, 380, 100, 98));
    limK.setBounds (scaled (704, 386, 100, 98));
    amountK.setBounds (scaled (427, 261, 190, 190));

    linkBtn.setBounds (scaled (54, 497, 126, 26));
    charBtn.setBounds (scaled (236, 493, 108, 26));
    toneBtn.setBounds (scaled (481, 200, 82, 18));
    limBtn.setBounds (scaled (710, 493, 88, 26));
    autoBtn.setBounds (scaled (863, 497, 126, 26));

    prevBtn.setBounds (scaled (334, 34, 28, 28));
    nextBtn.setBounds (scaled (662, 34, 28, 28));
    osBtn.setBounds (scaled (776, 34, 66, 28));
    abSwitch.setBounds (scaled (852, 34, 58, 28));
    activeBtn.setBounds (scaled (919, 33, 92, 30));

    inMeter.setBounds (scaled (75, 90, 90, 290));
    outMeter.setBounds (scaled (875, 90, 90, 290));
    grMeter.setBounds (scaled (695, 271, 118, 106));

    mbBtn.setBounds (scaled (150, 556, 100, 26));
    scBtn.setBounds (scaled (260, 556, 86, 26));
}

void KabokoAudioProcessorEditor::timerCallback()
{
    const auto m = proc.getMeters();
    inMeter.setLevels (m.inPeakL, m.inPeakR, m.inRmsL, m.inRmsR);
    outMeter.setLevels (m.outPeakL, m.outPeakR, m.outRmsL, m.outRmsR);
    grMeter.setValues (m.grLow, m.grMid, m.grHigh);

    const int os = juce::jlimit (0, 2, (int) proc.apvts.getRawParameterValue ("os")->load());
    osBtn.setLabel (os == 0 ? "OS 1X" : (os == 1 ? "OS 2X" : "OS 4X"));
    scBtn.setLabel (scBtn.getToggleState() ? "SC EXT" : "SC INT");

    if (auto* prm = proc.apvts.getParameter ("bypass"))
        activeBtn.setToggleState (prm->getValue() < 0.5f, juce::dontSendNotification);
    abSwitch.setSlot (proc.getSlot());

    limGrDb = m.limGr;
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (now - lastSweetMs > 350.0)
    {
        lastSweetMs = now;
        const float rms = inMeter.getRmsDb(), pk = inMeter.getPeakHoldDb();
        sweetRms = rms >= -18.0f && rms <= -14.0f;
        sweetPeak = pk >= -9.0f && pk <= -5.0f;
        sweetGr = grMeter.allInTarget();
        limGrDisp = limGrDb;
    }
    repaint();
}

void KabokoAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position / scale();
    const juce::Rectangle<float> clean (430, 497, 70, 18), balanced (500, 497, 84, 18), bold (584, 497, 70, 18);
    if (clean.contains (p))         setChoiceParam ("mode", 0);
    else if (balanced.contains (p)) setChoiceParam ("mode", 1);
    else if (bold.contains (p))     setChoiceParam ("mode", 2);
}

//==============================================================================
void KabokoAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (kui::bgOuter);
    g.addTransform (juce::AffineTransform::scale (scale()));

    // frame
    const juce::Rectangle<float> frame (11.0f, 15.0f, 1024.0f, 594.0f);
    g.setGradientFill (juce::ColourGradient (kui::frameTop, 0.0f, 15.0f, kui::frameBot, 0.0f, 609.0f, false));
    g.fillRoundedRectangle (frame, 18.0f);
    g.setColour (juce::Colour (0xff222c33));
    g.drawRoundedRectangle (frame, 18.0f, 1.2f);

    // header: logo + name
    g.setColour (kui::green);
    g.drawRoundedRectangle (32.0f, 33.0f, 32.0f, 30.0f, 6.0f, 1.6f);
    juce::Path wave;
    wave.startNewSubPath (37.0f, 55.0f);
    wave.lineTo (43.0f, 42.0f);
    wave.lineTo (48.0f, 50.0f);
    wave.lineTo (53.0f, 42.0f);
    wave.lineTo (59.0f, 55.0f);
    g.strokePath (wave, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (juce::Colours::white);
    g.setFont (fnt (21.0f, juce::Font::bold));
    g.drawText (kui::spaced ("KABOKO"), juce::Rectangle<float> (76.0f, 32.0f, 130.0f, 32.0f), juce::Justification::centredLeft);

    g.setColour (kui::green.withAlpha (0.8f));
    g.drawRoundedRectangle (216.0f, 37.0f, 66.0f, 22.0f, 3.0f, 1.2f);
    g.setColour (kui::green);
    g.setFont (fnt (11.0f, juce::Font::bold));
    g.drawText (kui::spaced ("MIXBUS"), juce::Rectangle<float> (216.0f, 37.0f, 66.0f, 22.0f), juce::Justification::centred);

    // preset box
    const juce::Rectangle<float> pb (368.0f, 33.0f, 286.0f, 30.0f);
    g.setColour (juce::Colour (0xff0b1216));
    g.fillRoundedRectangle (pb, 6.0f);
    g.setColour (kui::green.withAlpha (0.85f));
    g.drawRoundedRectangle (pb, 6.0f, 1.2f);
    g.setColour (kui::text);
    g.setFont (fnt (12.0f, juce::Font::bold));
    g.drawText (kui::spaced (kaboko::getPresets()[(size_t) proc.getPresetIndex()].name), pb, juce::Justification::centred);

    // main panel
    const juce::Rectangle<float> pnl (28.0f, 74.0f, 988.0f, 470.0f);
    g.setColour (kui::panel);
    g.fillRoundedRectangle (pnl, 14.0f);
    g.setColour (juce::Colour (0xff12403a));
    g.drawRoundedRectangle (pnl, 14.0f, 1.2f);
    g.setColour (kui::line);
    g.drawLine (196.0f, 90.0f, 196.0f, 528.0f, 1.0f);
    g.drawLine (848.0f, 90.0f, 848.0f, 528.0f, 1.0f);

    // amount panel
    const juce::Rectangle<float> ap (378.0f, 257.0f, 288.0f, 265.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0e1d1c), 522.0f, 356.0f, juce::Colour (0xff070b0e), 522.0f, 540.0f, true));
    g.fillRoundedRectangle (ap, 20.0f);
    g.setColour (juce::Colour (0xff1f2d33));
    g.drawRoundedRectangle (ap, 20.0f, 1.2f);
    for (size_t i = 0; i < stars.size(); ++i)
    {
        const auto s = stars[i];
        const float rr = (i % 3 == 0) ? 2.2f : 1.4f;
        if (std::hypot (s.x - 522.0f, s.y - 356.0f) > 95.0f)
        {
            g.setColour (juce::Colours::white.withAlpha ((i % 3 == 0) ? 0.75f : 0.4f));
            g.fillEllipse (s.x - rr, s.y - rr, rr * 2.0f, rr * 2.0f);
        }
    }

    const float amount = proc.apvts.getRawParameterValue ("amount")->load();
    g.setColour (kui::text);
    g.setFont (fnt (12.0f, juce::Font::bold));
    g.drawText (kui::spaced ("AMOUNT"), juce::Rectangle<float> (422.0f, 448.0f, 200.0f, 18.0f), juce::Justification::centred);
    g.setColour (juce::Colours::white);
    g.setFont (fnt (28.0f));
    g.drawText (juce::String ((int) std::lround (amount)) + "%", juce::Rectangle<float> (422.0f, 464.0f, 200.0f, 32.0f), juce::Justification::centred);

    const int mode = juce::jlimit (0, 2, (int) proc.apvts.getRawParameterValue ("mode")->load());
    g.setFont (fnt (10.0f, juce::Font::bold));
    const char* modes[3] = { "CLEAN", "BALANCED", "BOLD" };
    const juce::Rectangle<float> mr[3] { { 430, 497, 70, 18 }, { 500, 497, 84, 18 }, { 584, 497, 70, 18 } };
    for (int i = 0; i < 3; ++i)
    {
        g.setColour (i == mode ? kui::green : kui::dim);
        g.drawText (modes[i], mr[i], juce::Justification::centred);
    }
    g.setColour (kui::dim);
    g.drawText (juce::String::fromUTF8 ("\xC2\xB7"), juce::Rectangle<float> (490.0f, 497.0f, 20.0f, 18.0f), juce::Justification::centred);
    g.drawText (juce::String::fromUTF8 ("\xC2\xB7"), juce::Rectangle<float> (574.0f, 497.0f, 20.0f, 18.0f), juce::Justification::centred);

    // footer
    g.setColour (kui::line);
    g.drawLine (40.0f, 548.0f, 1006.0f, 548.0f, 1.0f);
    g.setColour (kui::dim);
    g.setFont (fnt (10.0f, juce::Font::bold));
    g.drawText (kui::spaced ("SWEET SPOT"), juce::Rectangle<float> (380.0f, 556.0f, 110.0f, 26.0f), juce::Justification::centredLeft);
    {
        struct Item { const char* txt; bool ok; float x, w; };
        const Item items[3] = { { "IN RMS -18..-14 dB", sweetRms, 480.0f, 128.0f },
                                { "PEAK -9..-5 dB",     sweetPeak, 616.0f, 100.0f },
                                { "GR ON TARGET",       sweetGr,   724.0f, 96.0f } };
        g.setFont (fnt (10.0f, juce::Font::bold));
        for (const auto& it : items)
        {
            const juce::Rectangle<float> rr (it.x, 561.0f, it.w, 16.0f);
            g.setColour (it.ok ? kui::green.withAlpha (0.18f) : juce::Colours::transparentBlack);
            g.fillRoundedRectangle (rr, 8.0f);
            g.setColour (it.ok ? kui::green : kui::dim);
            g.drawRoundedRectangle (rr, 8.0f, 1.0f);
            g.drawText (it.txt, rr, juce::Justification::centred);
        }
    }
    g.setColour (kui::dim);
    g.setFont (fnt (10.0f, juce::Font::bold));
    g.drawText (kui::spaced ("LIM GR"), juce::Rectangle<float> (850.0f, 556.0f, 70.0f, 26.0f), juce::Justification::centredRight);
    g.setColour (kui::green);
    g.drawText ((limGrDisp < 0.05f ? juce::String ("0.0") : "-" + juce::String (limGrDisp, 1)) + " dB",
                juce::Rectangle<float> (924.0f, 556.0f, 70.0f, 26.0f), juce::Justification::centredLeft);
}
