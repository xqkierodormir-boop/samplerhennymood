#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

// ============================================================================
//  SAMPLER HENNYMOOD  -  parte de AUDIO (el "motor")
//  Aca se carga el sonido y se reproduce cuando llegan notas MIDI.
// ============================================================================

// El sonido cargado (ya convertido a estereo en memoria)
struct SampleData
{
    juce::AudioBuffer<float> buffer;
    double sampleRate = 44100.0;
    juce::String name;
};

class SamplerProcessor : public juce::AudioProcessor
{
public:
    SamplerProcessor();
    ~SamplerProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SAMPLER HENNYMOOD"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Cargar un audio desde un archivo (wav, aiff, flac, mp3, ogg)
    bool loadSample (const juce::File& file, bool resetRegion = true);

    std::shared_ptr<const SampleData> getSample() const;
    int getSampleGeneration() const { return generation.load(); }

    static juce::String noteName (int midiNote);

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Valores de las perillas, leidos una vez por bloque de audio
    struct BlockParams
    {
        float startF = 0.0f, endF = 1.0f;   // recorte (0..1)
        float pitch = 0.0f;                 // semitonos
        float gain = 1.0f;                  // volumen (lineal)
        float attackMs = 1.0f, releaseMs = 80.0f;
        int   root = 60;
        bool  loop = false, reverse = false, pad = false;
    };

    // Una "voz" = una nota sonando
    struct Voice
    {
        bool active = false;
        int note = 0;
        float vel = 1.0f;
        double pos = 0.0;      // posicion de lectura dentro del sample
        float env = 0.0f;      // volumen de la envolvente (0..1)
        int stage = 0;         // 0 = attack, 1 = sostenida, 2 = release
        unsigned long age = 0;
        std::shared_ptr<const SampleData> data;
    };

    static constexpr int numVoices = 16;

    BlockParams readParams() const;
    void handleMidi (const juce::MidiMessage& m);
    void noteOn (int note, float vel);
    void noteOff (int note);
    void renderVoices (juce::AudioBuffer<float>& buffer, int start, int num);

    Voice voices[numVoices];
    BlockParams cur;
    double sr = 44100.0;
    unsigned long noteCounter = 0;

    juce::AudioFormatManager formatManager;
    mutable juce::SpinLock lock;
    std::shared_ptr<const SampleData> sample;
    std::atomic<int> generation { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SamplerProcessor)
};
