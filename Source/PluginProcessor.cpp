#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

// ----------------------------------------------------------------------------
//  Nombre de nota. En FL Studio la nota 60 se llama C5, por eso octava = nota / 12.
// ----------------------------------------------------------------------------
String SamplerProcessor::noteName (int midiNote)
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    midiNote = jlimit (0, 127, midiNote);
    return String (names[midiNote % 12]) + String (midiNote / 12);
}

// ----------------------------------------------------------------------------
//  Parametros (las perillas y botones). Cada uno tiene un ID, un nombre y un rango.
// ----------------------------------------------------------------------------
AudioProcessorValueTreeState::ParameterLayout SamplerProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;

    // recorte del sample (los marcadores de la forma de onda)
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "start", 1 }, "Start", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "end", 1 },   "End",   NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 1.0f));

    // ROOT: la nota original del sample (60 = C5 en FL)
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "root", 1 }, "Root", 0, 127, 60));

    // PITCH: subir o bajar el tono en semitonos
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "pitch", 1 }, "Pitch", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f));

    // VOLUME en dB
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "volume", 1 }, "Volume", NormalisableRange<float> (-48.0f, 6.0f, 0.1f), 0.0f));

    // ATTACK y RELEASE en milisegundos
    NormalisableRange<float> att (0.0f, 2000.0f, 0.1f);
    att.setSkewForCentre (100.0f);
    NormalisableRange<float> rel (1.0f, 5000.0f, 0.1f);
    rel.setSkewForCentre (300.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 },  "Attack",  att, 1.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release", rel, 80.0f));

    // Botones
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "loop", 1 },    "Loop",    false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "reverse", 1 }, "Reverse", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "pad", 1 },     "Pad mode", false));
    return l;
}

SamplerProcessor::SamplerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    formatManager.registerBasicFormats();
}

bool SamplerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == AudioChannelSet::stereo();
}

void SamplerProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& v : voices)
    {
        v.active = false;
        v.data.reset();
    }
}

// ----------------------------------------------------------------------------
//  Cargar un archivo de audio
// ----------------------------------------------------------------------------
bool SamplerProcessor::loadSample (const File& file, bool resetRegion)
{
    std::unique_ptr<AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 16)
        return false;

    // limite de 5 minutos para no llenar la memoria
    if ((double) reader->lengthInSamples > reader->sampleRate * 300.0)
        return false;

    const int len = (int) reader->lengthInSamples;
    const int chans = jmin (2, (int) reader->numChannels);

    AudioBuffer<float> tmp (chans, len);
    reader->read (&tmp, 0, len, 0, true, true);

    auto data = std::make_shared<SampleData>();
    data->buffer.setSize (2, len);
    data->buffer.copyFrom (0, 0, tmp, 0, 0, len);
    data->buffer.copyFrom (1, 0, tmp, chans > 1 ? 1 : 0, 0, len);   // si es mono, copia el mismo canal
    data->sampleRate = reader->sampleRate;
    data->name = file.getFileName();

    {
        const SpinLock::ScopedLockType sl (lock);
        sample = data;
    }
    ++generation;

    apvts.state.setProperty ("samplePath", file.getFullPathName(), nullptr);

    if (resetRegion)
    {
        if (auto* p = apvts.getParameter ("start")) p->setValueNotifyingHost (0.0f);
        if (auto* p = apvts.getParameter ("end"))   p->setValueNotifyingHost (1.0f);
    }
    return true;
}

std::shared_ptr<const SampleData> SamplerProcessor::getSample() const
{
    const SpinLock::ScopedLockType sl (lock);
    return sample;
}

// ----------------------------------------------------------------------------
//  Leer las perillas
// ----------------------------------------------------------------------------
SamplerProcessor::BlockParams SamplerProcessor::readParams() const
{
    BlockParams p;
    p.startF    = apvts.getRawParameterValue ("start")->load();
    p.endF      = apvts.getRawParameterValue ("end")->load();
    p.root      = (int) apvts.getRawParameterValue ("root")->load();
    p.pitch     = apvts.getRawParameterValue ("pitch")->load();
    p.gain      = Decibels::decibelsToGain (apvts.getRawParameterValue ("volume")->load(), -48.0f);
    p.attackMs  = apvts.getRawParameterValue ("attack")->load();
    p.releaseMs = apvts.getRawParameterValue ("release")->load();
    p.loop      = apvts.getRawParameterValue ("loop")->load() > 0.5f;
    p.reverse   = apvts.getRawParameterValue ("reverse")->load() > 0.5f;
    p.pad       = apvts.getRawParameterValue ("pad")->load() > 0.5f;
    return p;
}

// ----------------------------------------------------------------------------
//  Notas MIDI
// ----------------------------------------------------------------------------
void SamplerProcessor::noteOn (int note, float vel)
{
    auto data = getSample();
    if (data == nullptr)
        return;

    // buscar una voz libre; si no hay, robar la mas vieja
    Voice* v = nullptr;
    for (auto& c : voices)
        if (! c.active) { v = &c; break; }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& c : voices)
            if (c.age < v->age) v = &c;
    }

    const int len = data->buffer.getNumSamples();
    v->data = data;
    v->note = note;
    v->vel = vel;
    v->env = 0.0f;
    v->stage = 0;
    v->age = ++noteCounter;
    v->pos = cur.reverse ? jmax (0.0, (double) cur.endF * len - 1.0) : (double) cur.startF * len;
    v->active = true;
}

void SamplerProcessor::noteOff (int note)
{
    // en modo PAD (sin loop) el sonido suena entero aunque sueltes la tecla
    if (cur.pad && ! cur.loop)
        return;

    for (auto& v : voices)
        if (v.active && v.note == note && v.stage < 2)
            v.stage = 2;
}

void SamplerProcessor::handleMidi (const MidiMessage& m)
{
    if (m.isNoteOn())
        noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        noteOff (m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        for (auto& v : voices) v.active = false;
}

// ----------------------------------------------------------------------------
//  Generar el sonido de todas las voces
// ----------------------------------------------------------------------------
void SamplerProcessor::renderVoices (AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0) return;

    float* outL = buffer.getWritePointer (0, start);
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, start) : nullptr;

    const float attackInc  = 1.0f / (jmax (1.0f, cur.attackMs)  * 0.001f * (float) sr);
    const float releaseInc = 1.0f / (jmax (1.0f, cur.releaseMs) * 0.001f * (float) sr);

    for (auto& v : voices)
    {
        if (! v.active || v.data == nullptr)
            continue;

        const auto& buf = v.data->buffer;
        const int len = buf.getNumSamples();
        const float* srcL = buf.getReadPointer (0);
        const float* srcR = buf.getReadPointer (1);

        // zona activa del sample (entre los marcadores)
        double s0 = (double) cur.startF * len;
        double s1 = (double) cur.endF * len;
        if (s1 - s0 < 16.0) s1 = jmin ((double) len, s0 + 16.0);
        if (s1 - s0 < 16.0) s0 = jmax (0.0, s1 - 16.0);
        const double regionLen = s1 - s0;

        // velocidad de lectura: define el tono
        // modo teclas: cada nota cambia el tono. modo PAD: todas suenan igual.
        const double semis = (cur.pad ? 0.0 : (double) (v.note - cur.root)) + (double) cur.pitch;
        const double step = std::pow (2.0, semis / 12.0) * (v.data->sampleRate / sr);
        const double fadeSrc = 64.0 * step;

        for (int i = 0; i < num; ++i)
        {
            // envolvente (attack y release)
            if (v.stage == 0)
            {
                v.env += attackInc;
                if (v.env >= 1.0f) { v.env = 1.0f; v.stage = 1; }
            }
            else if (v.stage == 2)
            {
                v.env -= releaseInc;
                if (v.env <= 0.0f) { v.active = false; break; }
            }

            // si la posicion quedo fuera de la zona (porque moviste un marcador)
            if (v.pos < s0) v.pos = s0;
            if (v.pos >= s1) v.pos = cur.reverse ? s1 - 1.0 : (cur.loop ? s0 : v.pos);

            // leer el sample con interpolacion lineal
            int i0 = (int) v.pos;
            const float fr = (float) (v.pos - (double) i0);
            i0 = jlimit (0, len - 1, i0);
            const int i1 = jmin (i0 + 1, len - 1);
            const float l = srcL[i0] + (srcL[i1] - srcL[i0]) * fr;
            const float r = srcR[i0] + (srcR[i1] - srcR[i0]) * fr;

            // pequeno fade al final para que no haga "clic"
            float g = v.env * v.vel * cur.gain;
            if (! cur.loop)
            {
                const double dist = cur.reverse ? (v.pos - s0) : (s1 - v.pos);
                if (dist < fadeSrc) g *= (float) jmax (0.0, dist / fadeSrc);
            }

            outL[i] += l * g;
            if (outR != nullptr) outR[i] += r * g;

            // avanzar la lectura
            v.pos += cur.reverse ? -step : step;

            if (! cur.reverse)
            {
                if (v.pos >= s1)
                {
                    if (cur.loop) v.pos = s0 + std::fmod (v.pos - s0, regionLen);
                    else { v.active = false; break; }
                }
            }
            else
            {
                if (v.pos < s0)
                {
                    if (cur.loop) v.pos = s1 - std::fmod (s0 - v.pos, regionLen);
                    else { v.active = false; break; }
                }
            }
        }

        if (! v.active)
            v.data.reset();
    }
}

// ----------------------------------------------------------------------------
//  Se llama muchas veces por segundo con un pedacito de audio
// ----------------------------------------------------------------------------
void SamplerProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    buffer.clear();
    cur = readParams();

    // procesar las notas MIDI en el momento exacto en que llegan
    int pos = 0;
    for (const auto metadata : midi)
    {
        const int t = jlimit (pos, buffer.getNumSamples(), metadata.samplePosition);
        renderVoices (buffer, pos, t - pos);
        handleMidi (metadata.getMessage());
        pos = t;
    }
    renderVoices (buffer, pos, buffer.getNumSamples() - pos);
}

// ----------------------------------------------------------------------------
//  Guardar / cargar el estado (para que al abrir el proyecto vuelva el sonido)
// ----------------------------------------------------------------------------
void SamplerProcessor::getStateInformation (MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void SamplerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (ValueTree::fromXml (*xml));
            const String path = apvts.state.getProperty ("samplePath").toString();
            if (path.isNotEmpty() && File (path).existsAsFile())
                loadSample (File (path), false);
        }
    }
}

AudioProcessorEditor* SamplerProcessor::createEditor()
{
    return new SamplerEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SamplerProcessor();
}
