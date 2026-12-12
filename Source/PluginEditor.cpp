#include "PluginEditor.h"

using namespace juce;

// ----------------------------------------------------------------------------
//  ESTILO (colores y dibujo de perillas / botones)
// ----------------------------------------------------------------------------
SamplerLookAndFeel::SamplerLookAndFeel()
{
    setColour (Slider::textBoxTextColourId, col::white);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Label::textColourId, col::grey);
}

void SamplerLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                           float startAngle, float endAngle, Slider&)
{
    auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float thickness = 3.0f;
    const float arcR = radius - thickness * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (col::dark);
    g.strokePath (track, PathStrokeType (thickness, PathStrokeType::curved, PathStrokeType::rounded));

    Path value;
    value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
    g.setColour (col::white);
    g.strokePath (value, PathStrokeType (thickness, PathStrokeType::curved, PathStrokeType::rounded));

    const float kr = arcR * 0.72f;
    g.setColour (col::black);
    g.fillEllipse (Rectangle<float> (kr * 2.0f, kr * 2.0f).withCentre (centre));
    g.setColour (col::grey);
    g.drawEllipse (Rectangle<float> (kr * 2.0f, kr * 2.0f).withCentre (centre), 1.0f);

    Line<float> mark (centre.x + kr * 0.4f * std::sin (angle), centre.y - kr * 0.4f * std::cos (angle),
                      centre.x + kr * 0.9f * std::sin (angle), centre.y - kr * 0.9f * std::cos (angle));
    g.setColour (col::white);
    g.drawLine (mark, 2.0f);
}

void SamplerLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    g.setColour (on ? col::white : (highlighted ? col::dark : col::black));
    g.fillRect (r);
    g.setColour (on ? col::white : col::grey);
    g.drawRect (r, 1.0f);
}

void SamplerLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setColour (b.getToggleState() ? col::black : col::white);
    g.setFont (Font (FontOptions (14.0f, Font::bold)));
    g.drawText (b.getButtonText(), b.getLocalBounds(), Justification::centred);
}

// ----------------------------------------------------------------------------
//  FORMA DE ONDA
// ----------------------------------------------------------------------------
WaveformView::WaveformView (SamplerProcessor& p) : proc (p)
{
    startP = dynamic_cast<AudioParameterFloat*> (p.apvts.getParameter ("start"));
    endP   = dynamic_cast<AudioParameterFloat*> (p.apvts.getParameter ("end"));
}

Rectangle<float> WaveformView::plot() const
{
    return getLocalBounds().toFloat().reduced (12.0f, 22.0f);
}

void WaveformView::rebuildPeaks()
{
    sample = proc.getSample();
    peaksGeneration = proc.getSampleGeneration();
    peaksWidth = getWidth();
    mins.clear();
    maxs.clear();
    if (sample == nullptr) return;

    const int len = sample->buffer.getNumSamples();
    const int W = jmax (1, (int) plot().getWidth());
    const float* l = sample->buffer.getReadPointer (0);
    const float* r = sample->buffer.getReadPointer (1);
    mins.assign ((size_t) W, 0.0f);
    maxs.assign ((size_t) W, 0.0f);

    for (int x = 0; x < W; ++x)
    {
        const int64 a = (int64) x * len / W;
        const int64 b = jmax (a + 1, (int64) (x + 1) * len / W);
        float mn = 1.0e9f, mx = -1.0e9f;
        for (int64 i = a; i < b && i < len; ++i)
        {
            const float s = 0.5f * (l[i] + r[i]);
            mn = jmin (mn, s);
            mx = jmax (mx, s);
        }
        mins[(size_t) x] = mn;
        maxs[(size_t) x] = mx;
    }
}

void WaveformView::paint (Graphics& g)
{
    g.setColour (col::panel);
    g.fillRect (getLocalBounds());
    g.setColour (col::dark);
    g.drawRect (getLocalBounds(), 1);

    if (peaksGeneration != proc.getSampleGeneration() || peaksWidth != getWidth())
        rebuildPeaks();

    const auto p = plot();

    if (sample == nullptr)
    {
        g.setColour (col::grey);
        g.setFont (Font (FontOptions (20.0f, Font::bold)));
        g.drawText ("DROP A SOUND HERE", getLocalBounds().withTrimmedBottom (20), Justification::centred);
        g.setFont (Font (FontOptions (13.0f)));
        g.setColour (col::dim);
        g.drawText ("or press LOAD", getLocalBounds().withTrimmedTop (40), Justification::centred);
        return;
    }

    const float xs = p.getX() + startP->get() * p.getWidth();
    const float xe = p.getX() + endP->get() * p.getWidth();

    // linea central
    g.setColour (col::dark);
    g.drawHorizontalLine ((int) p.getCentreY(), p.getX(), p.getRight());

    // onda: blanca dentro de los marcadores, gris fuera
    const int W = (int) mins.size();
    for (int x = 0; x < W; ++x)
    {
        const float px = p.getX() + (float) x;
        const float y1 = p.getCentreY() - jlimit (-1.0f, 1.0f, maxs[(size_t) x]) * p.getHeight() * 0.5f;
        const float y2 = p.getCentreY() - jlimit (-1.0f, 1.0f, mins[(size_t) x]) * p.getHeight() * 0.5f;
        g.setColour (px >= xs && px <= xe ? col::white : col::dim);
        g.fillRect (px, y1, 1.0f, jmax (1.0f, y2 - y1));
    }

    // marcadores de inicio y fin
    for (int k = 0; k < 2; ++k)
    {
        const float x = k == 0 ? xs : xe;
        g.setColour (col::white);
        g.fillRect (x - 1.0f, p.getY() - 8.0f, 2.0f, p.getHeight() + 16.0f);
        Path tab;
        if (k == 0) tab.addTriangle (x, p.getY() - 8.0f, x + 12.0f, p.getY() - 8.0f, x, p.getY() + 6.0f);
        else        tab.addTriangle (x, p.getBottom() + 8.0f, x - 12.0f, p.getBottom() + 8.0f, x, p.getBottom() - 6.0f);
        g.fillPath (tab);
    }

    // nombre del archivo
    g.setColour (col::grey);
    g.setFont (Font (FontOptions (12.0f)));
    g.drawText (sample->name, getLocalBounds().reduced (14, 2).removeFromTop (18), Justification::centredRight);
}

void WaveformView::mouseDown (const MouseEvent& e)
{
    dragging = 0;
    if (sample == nullptr) return;
    const auto p = plot();
    const float xs = p.getX() + startP->get() * p.getWidth();
    const float xe = p.getX() + endP->get() * p.getWidth();
    const float ds = std::abs (e.position.x - xs), de = std::abs (e.position.x - xe);

    if (jmin (ds, de) > 14.0f) return;
    dragging = ds <= de ? 1 : 2;
    (dragging == 1 ? startP : endP)->beginChangeGesture();
}

void WaveformView::mouseDrag (const MouseEvent& e)
{
    if (dragging == 0) return;
    const auto p = plot();
    const float v = jlimit (0.0f, 1.0f, (e.position.x - p.getX()) / p.getWidth());
    if (dragging == 1)
        startP->setValueNotifyingHost (startP->convertTo0to1 (jmin (v, endP->get() - 0.01f)));
    else
        endP->setValueNotifyingHost (endP->convertTo0to1 (jmax (v, startP->get() + 0.01f)));
}

void WaveformView::mouseUp (const MouseEvent&)
{
    if (dragging == 1) startP->endChangeGesture();
    if (dragging == 2) endP->endChangeGesture();
    dragging = 0;
}

void WaveformView::mouseDoubleClick (const MouseEvent&)
{
    // doble clic = volver a mostrar el sample completo
    startP->beginChangeGesture(); endP->beginChangeGesture();
    startP->setValueNotifyingHost (0.0f);
    endP->setValueNotifyingHost (1.0f);
    startP->endChangeGesture(); endP->endChangeGesture();
}

// ----------------------------------------------------------------------------
//  VENTANA PRINCIPAL
// ----------------------------------------------------------------------------
void SamplerEditor::setupKnob (int i, const String& label, const String& paramId)
{
    auto& s = knobs[i];
    s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (Slider::TextBoxBelow, false, 90, 18);
    s.setTextBoxIsEditable (false);
    s.setRotaryParameters (degreesToRadians (225.0f), degreesToRadians (495.0f), true);

    knobLabels[i].setText (label, dontSendNotification);
    knobLabels[i].setJustificationType (Justification::centred);
    knobLabels[i].setFont (Font (FontOptions (13.0f)));
    addAndMakeVisible (knobLabels[i]);

    sliderAttachments.push_back (std::make_unique<SliderAttach> (processor.apvts, paramId, s));
    if (auto* par = processor.apvts.getParameter (paramId))
        s.setDoubleClickReturnValue (true, par->convertFrom0to1 (par->getDefaultValue()));
    addAndMakeVisible (s);
}

SamplerEditor::SamplerEditor (SamplerProcessor& p)
    : AudioProcessorEditor (&p), processor (p), waveform (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (waveform);

    setupKnob (0, "ROOT",    "root");
    setupKnob (1, "PITCH",   "pitch");
    setupKnob (2, "VOLUME",  "volume");
    setupKnob (3, "ATTACK",  "attack");
    setupKnob (4, "RELEASE", "release");

    // como se escriben los valores debajo de cada perilla
    knobs[0].textFromValueFunction = [] (double v) { return SamplerProcessor::noteName ((int) v); };
    knobs[1].textFromValueFunction = [] (double v) { return String (v > 0.049 ? "+" : "") + String (v, 1) + " st"; };
    knobs[2].textFromValueFunction = [] (double v) { return v <= -47.9 ? String ("-inf") : String (v, 1) + " dB"; };
    auto ms = [] (double v) { return v >= 1000.0 ? String (v / 1000.0, 2) + " s" : String (roundToInt (v)) + " ms"; };
    knobs[3].textFromValueFunction = ms;
    knobs[4].textFromValueFunction = ms;
    for (auto& k : knobs) k.updateText();

    for (auto* b : { &loopButton, &reverseButton, &modeButton })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    addAndMakeVisible (loadButton);
    loadButton.onClick = [this] { openFileChooser(); };

    loopAttach    = std::make_unique<ButtonAttach> (p.apvts, "loop", loopButton);
    reverseAttach = std::make_unique<ButtonAttach> (p.apvts, "reverse", reverseButton);
    modeAttach    = std::make_unique<ButtonAttach> (p.apvts, "pad", modeButton);

    setSize (720, 520);
    startTimerHz (30);
}

SamplerEditor::~SamplerEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SamplerEditor::timerCallback()
{
    // el boton MODE cambia de texto: KEYS (cada tecla = otra nota) / PAD (todas suenan igual)
    const String t = modeButton.getToggleState() ? "PAD" : "KEYS";
    if (modeButton.getButtonText() != t)
        modeButton.setButtonText (t);
    waveform.repaint();
}

void SamplerEditor::openFileChooser()
{
    chooser = std::make_unique<FileChooser> ("Elegi un sonido", File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [this] (const FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile())
                                  processor.loadSample (f);
                          });
}

bool SamplerEditor::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files)
        if (File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"))
            return true;
    return false;
}

void SamplerEditor::filesDropped (const StringArray& files, int, int)
{
    for (auto& f : files)
        if (File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"))
        {
            processor.loadSample (File (f));
            break;
        }
}

void SamplerEditor::paint (Graphics& g)
{
    g.fillAll (col::black);
    g.setColour (col::white);
    g.setFont (Font (FontOptions (28.0f, Font::bold)));
    g.drawText ("SAMPLER HENNYMOOD", getLocalBounds().removeFromTop (56), Justification::centred);
}

void SamplerEditor::resized()
{
    auto area = getLocalBounds().reduced (20, 0);
    area.removeFromTop (56);
    waveform.setBounds (area.removeFromTop (230));
    area.removeFromTop (16);

    // fila de perillas
    auto row = area.removeFromTop (130);
    const int w = row.getWidth() / numKnobs;
    for (int i = 0; i < numKnobs; ++i)
    {
        auto cell = row.removeFromLeft (w);
        knobLabels[i].setBounds (cell.removeFromTop (20));
        knobs[i].setBounds (cell);
    }

    area.removeFromTop (12);

    // fila de botones
    auto buttons = area.removeFromTop (40);
    const int bw = buttons.getWidth() / 4;
    for (auto* b : { &loadButton, &loopButton, &reverseButton, &modeButton })
        b->setBounds (buttons.removeFromLeft (bw).reduced (8, 0));
}
