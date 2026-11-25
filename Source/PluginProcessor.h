#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Dsp.h"

class MastermindAudioProcessor : public juce::AudioProcessor
{
public:
    MastermindAudioProcessor();
    ~MastermindAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    enum { scInternal = 0, scExternal = 1 };

    // Zona objetivo de nivel de entrada (RMS, dBFS)
    static constexpr float targetLowDb  = -20.0f;
    static constexpr float targetHighDb = -14.0f;

    // --- Medidores (escribe el audio, lee la interfaz) ---
    std::atomic<float> uiInRms { -100.0f }, uiOutRms { -100.0f };   // dB
    std::atomic<float> uiInPeak { 0.0f }, uiOutPeak { 0.0f };       // lineal, máximo desde la última lectura
    std::atomic<float> uiBandGr[3] { { 0.0f }, { 0.0f }, { 0.0f } }; // dB positivos
    std::atomic<float> uiLimGr { 0.0f };
    std::atomic<bool>  uiSidechainConnected { false };

private:
    // Igual a 'a' hasta el 50 %, luego crece más suave (0.75 al 100 %)
    static float satCurve (float a) { return a <= 0.5f ? a : a * (1.25f - 0.5f * a); }
    void updateFilters (float amount, float lowDb, float midDb, float highDb);
    static void storeMax (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); }

    std::atomic<float>* pInput = nullptr;
    std::atomic<float>* pAmount = nullptr;
    std::atomic<float>* pLow = nullptr;
    std::atomic<float>* pMid = nullptr;
    std::atomic<float>* pHigh = nullptr;
    std::atomic<float>* pSidechain = nullptr;
    std::atomic<float>* pLimiter = nullptr;
    std::atomic<float>* pDrive = nullptr;
    std::atomic<float>* pCeiling = nullptr;
    std::atomic<float>* pOutput = nullptr;

    double fs = 44100.0;
    int numCh = 2;

    // Etapa 1: limpieza + curva de firma
    qk::Biquad hpIn, sigLow, sigMud, sigPresence, sigAir;
    // Etapa 2 (sobremuestreada x2): saturación + excitador
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    qk::Biquad excHp1, excHp2, dcBlock, satSplit;
    // Etapa 3: multibanda
    juce::dsp::LinkwitzRileyFilter<float> xLow, xHigh, xLowAp, scLow, scHigh;
    qk::BandComp comp[3];
    // Etapa 4: EQ del usuario
    qk::Biquad userLow, userMid, userHigh;
    // Etapa 5: limitador
    qk::Limiter limiter;

    juce::SmoothedValue<float> inGain, outGain, driveGain;
    float amountSm = 0.5f;
    bool firstBlock = true;
    float inMs[2] {}, outMs[2] {}, rmsCoef = 0.0f;
    int scSilentSamples = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MastermindAudioProcessor)
};
