#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ids
{
    static const juce::String input     { "input" };
    static const juce::String amount    { "amount" };
    static const juce::String low       { "low" };
    static const juce::String mid       { "mid" };
    static const juce::String high      { "high" };
    static const juce::String sidechain { "sidechain" };
    static const juce::String limiter   { "limiter" };
    static const juce::String drive     { "drive" };
    static const juce::String ceiling   { "ceiling" };
    static const juce::String output    { "output" };
}

//==============================================================================
MastermindAudioProcessor::MastermindAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "MastermindState", createParameterLayout())
{
    pInput     = apvts.getRawParameterValue (ids::input);
    pAmount    = apvts.getRawParameterValue (ids::amount);
    pLow       = apvts.getRawParameterValue (ids::low);
    pMid       = apvts.getRawParameterValue (ids::mid);
    pHigh      = apvts.getRawParameterValue (ids::high);
    pSidechain = apvts.getRawParameterValue (ids::sidechain);
    pLimiter   = apvts.getRawParameterValue (ids::limiter);
    pDrive     = apvts.getRawParameterValue (ids::drive);
    pCeiling   = apvts.getRawParameterValue (ids::ceiling);
    pOutput    = apvts.getRawParameterValue (ids::output);
}

juce::AudioProcessorValueTreeState::ParameterLayout MastermindAudioProcessor::createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    const auto dbAttr = [] (int decimals)
    {
        return AudioParameterFloatAttributes().withLabel ("dB")
                 .withStringFromValueFunction ([decimals] (float v, int)
                 {
                     return (v > 0.04f ? "+" : "") + String (v, decimals) + " dB";
                 });
    };

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::input, 1 }, "Input",
                                                        NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, dbAttr (1)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::amount, 1 }, "Amount",
                                                        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
                                                        AudioParameterFloatAttributes().withLabel ("%")
                                                          .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::low, 1 }, "Low",
                                                        NormalisableRange<float> (-6.0f, 6.0f, 0.1f), 0.0f, dbAttr (1)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::mid, 1 }, "Mid",
                                                        NormalisableRange<float> (-6.0f, 6.0f, 0.1f), 0.0f, dbAttr (1)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::high, 1 }, "High",
                                                        NormalisableRange<float> (-6.0f, 6.0f, 0.1f), 0.0f, dbAttr (1)));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::sidechain, 1 }, "Sidechain",
                                                         StringArray { "Internal", "External" }, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::limiter, 1 }, "Limiter", true));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::drive, 1 }, "Limiter Gain",
                                                        NormalisableRange<float> (0.0f, 18.0f, 0.1f), 0.0f, dbAttr (1)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::ceiling, 1 }, "Ceiling",
                                                        NormalisableRange<float> (-12.0f, 0.0f, 0.1f), -0.3f, dbAttr (1)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::output, 1 }, "Output",
                                                        NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, dbAttr (1)));
    return { p.begin(), p.end() };
}

//==============================================================================
bool MastermindAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.getMainInputChannelSet() != mainOut)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void MastermindAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = sampleRate;
    numCh = juce::jlimit (1, 2, getMainBusNumOutputChannels());

    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        (size_t) numCh, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampler->initProcessing ((size_t) samplesPerBlock);
    oversampler->reset();

    const double fsOs = fs * 2.0;
    excHp1.highPass (fsOs, 4500.0, 0.707);
    excHp2.highPass (fsOs, 4500.0, 0.707);
    dcBlock.highPass (fsOs, 8.0, 0.707);
    satSplit.lowPass (fsOs, 250.0, 0.707);
    hpIn.highPass (fs, 15.0, 0.707);
    for (auto* b : { &hpIn, &sigLow, &sigMud, &sigPresence, &sigAir, &excHp1, &excHp2, &dcBlock, &satSplit, &userLow, &userMid, &userHigh })
        b->reset();

    juce::dsp::ProcessSpec spec { fs, (juce::uint32) samplesPerBlock, 2 };
    for (auto* f : { &xLow, &scLow })   { f->prepare (spec); f->setCutoffFrequency (150.0f); }
    for (auto* f : { &xHigh, &scHigh }) { f->prepare (spec); f->setCutoffFrequency (3000.0f); }
    xLowAp.prepare (spec);
    xLowAp.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
    xLowAp.setCutoffFrequency (3000.0f);

    comp[0].prepare (fs, 30.0f, 220.0f);   // release más largo: menos distorsión en graves
    comp[1].prepare (fs, 12.0f, 120.0f);
    comp[2].prepare (fs, 4.0f, 80.0f);

    limiter.prepare (fs, numCh);

    for (auto* s : { &inGain, &outGain, &driveGain })
        s->reset (fs, 0.03);
    inGain.setCurrentAndTargetValue (qk::dbToGain (pInput->load()));
    outGain.setCurrentAndTargetValue (qk::dbToGain (pOutput->load()));
    driveGain.setCurrentAndTargetValue (pLimiter->load() > 0.5f ? qk::dbToGain (pDrive->load()) : 1.0f);

    rmsCoef = (float) std::exp (-1.0 / (0.3 * fs));
    inMs[0] = inMs[1] = outMs[0] = outMs[1] = 0.0f;
    firstBlock = true;
    scSilentSamples = (int) fs;

    setLatencySamples ((int) std::round (oversampler->getLatencyInSamples()) + limiter.getLatency());
}

void MastermindAudioProcessor::updateFilters (float a, float lowDb, float midDb, float highDb)
{
    // Curva de firma: graves con cuerpo, menos "barro", presencia y aire.
    sigLow.lowShelf (fs, 75.0, 0.7, 2.5 * satCurve (a));
    sigMud.peak (fs, 280.0, 0.9, -1.5 * a);
    sigPresence.peak (fs, 3200.0, 0.8, 1.0 * a);
    sigAir.highShelf (fs, juce::jmin (11000.0, fs * 0.45), 0.7, 2.0 * a);

    userLow.lowShelf (fs, 90.0, 0.7, lowDb);
    userMid.peak (fs, 1500.0, 0.5, midDb);
    userHigh.highShelf (fs, juce::jmin (10000.0, fs * 0.45), 0.7, highDb);
}

//==============================================================================
void MastermindAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto main = getBusBuffer (buffer, false, 0);
    const int n = main.getNumSamples();
    const int ch = juce::jmin (numCh, main.getNumChannels());
    if (n == 0 || ch == 0) return;

    // --- Parámetros ---
    const bool limOn = pLimiter->load() > 0.5f;
    inGain.setTargetValue (qk::dbToGain (pInput->load()));
    outGain.setTargetValue (qk::dbToGain (pOutput->load()));
    driveGain.setTargetValue (limOn ? qk::dbToGain (pDrive->load()) : 1.0f);
    const float ceiling = qk::dbToGain (pCeiling->load());

    const float amountTarget = pAmount->load() * 0.01f;
    if (firstBlock) { amountSm = amountTarget; firstBlock = false; }
    else            amountSm += (amountTarget - amountSm) * (1.0f - std::exp (-(float) n / (0.05f * (float) fs)));
    const float a = amountSm;
    updateFilters (a, pLow->load(), pMid->load(), pHigh->load());

    // --- Sidechain externo ---
    // (punteros directos: copiar un AudioBuffer asignaría memoria en el hilo de audio)
    const float* scp[2] = { nullptr, nullptr };
    int scCh = 0;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        scCh = juce::jmin (2, getBus (true, 1)->getNumberOfChannels());
        float mag = 0.0f;
        for (int c = 0; c < scCh; ++c)
        {
            const int idx = getChannelIndexInProcessBlockBuffer (true, 1, c);
            if (idx >= buffer.getNumChannels()) { scCh = c; break; }
            scp[c] = buffer.getReadPointer (idx);
            mag = juce::jmax (mag, buffer.getMagnitude (idx, 0, n));
        }
        if (scCh > 0 && mag > 1.0e-5f) scSilentSamples = 0;
        else                           scSilentSamples += n;
    }
    else
    {
        scSilentSamples += n;
    }
    scSilentSamples = juce::jmin (scSilentSamples, (int) fs * 10);
    const bool scConnected = scCh > 0 && scSilentSamples < (int) fs;
    uiSidechainConnected.store (scConnected);
    const bool useExt = (int) pSidechain->load() == scExternal && scConnected;

    float* d[2] = { main.getWritePointer (0), main.getWritePointer (ch > 1 ? 1 : 0) };

    // --- Etapa 1: entrada, medidor, limpieza y curva de firma ---
    float inPeak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float g = inGain.getNextValue();
        for (int c = 0; c < ch; ++c)
        {
            float x = d[c][i] * g;
            inPeak = juce::jmax (inPeak, std::abs (x));
            inMs[c] = x * x + rmsCoef * (inMs[c] - x * x);
            x = hpIn.process (c, x);
            x = sigLow.process (c, x);
            x = sigMud.process (c, x);
            x = sigPresence.process (c, x);
            x = sigAir.process (c, x);
            d[c][i] = x;
        }
    }

    // --- Etapa 2: saturación y excitador (sobremuestreo x2) ---
    {
        juce::dsp::AudioBlock<float> block (main);
        auto sub = block.getSubsetChannelBlock (0, (size_t) ch);
        auto up = oversampler->processSamplesUp (sub);
        // Por encima del 50 % la saturación crece más despacio, y los graves
        // (< 250 Hz) se saturan cada vez menos para no ensuciarse.
        const float sa = satCurve (a);
        const float drive = 1.0f + 1.3f * sa;
        const float wet = 0.65f * sa;
        const float lowFactor = 1.0f - 1.2f * juce::jmax (0.0f, a - 0.5f);   // 1 hasta 50 %, 0.4 al 100 %
        const float driveLow = 1.0f + (drive - 1.0f) * lowFactor;
        const float wetLow = wet * lowFactor;
        const float exc = 0.08f * a;
        for (int c = 0; c < ch; ++c)
        {
            float* s = up.getChannelPointer ((size_t) c);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
            {
                const float x = s[i];
                const float lo = satSplit.process (c, x);
                const float hi = x - lo;
                float y = lo + wetLow * (qk::tubeShape (lo, driveLow, 0.15f) - lo)
                        + hi + wet * (qk::tubeShape (hi, drive, 0.15f) - hi);
                const float h = excHp1.process (c, y);
                y += exc * excHp2.process (c, std::tanh (4.0f * h) * 0.25f);
                s[i] = dcBlock.process (c, y);
            }
        }
        oversampler->processSamplesDown (sub);
    }

    // --- Etapa 3: compresión multibanda + imagen estéreo + EQ del usuario ---
    static constexpr float thrOffset[3] = { 0.0f, -2.0f, -4.0f };
    static constexpr float ratioScale[3] = { 1.0f, 1.0f, 0.85f };
    const float baseThr = -6.0f - 22.0f * a;
    const float baseRatio = 1.5f + 1.5f * a;
    float thr[3], ratio[3], makeup[3];
    for (int b = 0; b < 3; ++b)
    {
        thr[b] = baseThr + thrOffset[b];
        ratio[b] = 1.0f + (baseRatio - 1.0f) * ratioScale[b];
        // Recupera parte del nivel perdido (0 dB con Amount al 0 %)
        makeup[b] = 0.55f * (-baseThr - 6.0f) * (1.0f - 1.0f / ratio[b]);
    }
    const float sideScale[3] = { 1.0f - 0.7f * a, 1.0f + 0.15f * a, 1.0f + 0.35f * a };

    float maxGr[3] = { 0.0f, 0.0f, 0.0f };

    for (int i = 0; i < n; ++i)
    {
        float band[3][2] {};
        float det[3] = { 0.0f, 0.0f, 0.0f };

        for (int c = 0; c < ch; ++c)
        {
            float lo, rest, mi, hi;
            xLow.processSample (c, d[c][i], lo, rest);
            xHigh.processSample (c, rest, mi, hi);
            lo = xLowAp.processSample (c, lo);
            band[0][c] = lo; band[1][c] = mi; band[2][c] = hi;
            if (! useExt)
            {
                det[0] = juce::jmax (det[0], std::abs (lo));
                det[1] = juce::jmax (det[1], std::abs (mi));
                det[2] = juce::jmax (det[2], std::abs (hi));
            }
        }

        if (useExt)
        {
            for (int c = 0; c < scCh; ++c)
            {
                float lo, rest, mi, hi;
                scLow.processSample (c, scp[c][i], lo, rest);
                scHigh.processSample (c, rest, mi, hi);
                det[0] = juce::jmax (det[0], std::abs (lo));
                det[1] = juce::jmax (det[1], std::abs (mi));
                det[2] = juce::jmax (det[2], std::abs (hi));
            }
        }

        float out[2] = { 0.0f, 0.0f };
        for (int b = 0; b < 3; ++b)
        {
            const float grDb = comp[b].process (det[b], thr[b], ratio[b], 8.0f);
            maxGr[b] = juce::jmax (maxGr[b], -grDb);
            const float g = qk::dbToGain (grDb + makeup[b]);

            if (ch == 2)
            {
                const float m = 0.5f * (band[b][0] + band[b][1]);
                const float s = 0.5f * (band[b][0] - band[b][1]) * sideScale[b];
                out[0] += (m + s) * g;
                out[1] += (m - s) * g;
            }
            else
            {
                out[0] += band[b][0] * g;
            }
        }

        const float dg = driveGain.getNextValue();
        for (int c = 0; c < ch; ++c)
        {
            float x = userLow.process (c, out[c]);
            x = userMid.process (c, x);
            x = userHigh.process (c, x);
            d[c][i] = x * dg;
        }
    }

    // --- Etapa 4: limitador (siempre retrasa, para latencia constante) ---
    const float limGr = limiter.process (d, n, ceiling, limOn);

    // --- Salida y medidores ---
    float outPeak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float g = outGain.getNextValue();
        for (int c = 0; c < ch; ++c)
        {
            const float x = d[c][i] * g;
            d[c][i] = x;
            outPeak = juce::jmax (outPeak, std::abs (x));
            outMs[c] = x * x + rmsCoef * (outMs[c] - x * x);
        }
    }

    for (int c = ch; c < main.getNumChannels(); ++c)
        main.clear (c, 0, n);

    const auto msToDb = [ch] (const float* ms)
    {
        float sum = 0.0f;
        for (int c = 0; c < ch; ++c) sum += ms[c];
        return 10.0f * std::log10 (juce::jmax (sum / (float) ch, 1.0e-10f));
    };
    uiInRms.store (msToDb (inMs));
    uiOutRms.store (msToDb (outMs));
    storeMax (uiInPeak, inPeak);
    storeMax (uiOutPeak, outPeak);
    for (int b = 0; b < 3; ++b) storeMax (uiBandGr[b], maxGr[b]);
    storeMax (uiLimGr, limGr);
}

//==============================================================================
juce::AudioProcessorEditor* MastermindAudioProcessor::createEditor()
{
    return new MastermindAudioProcessorEditor (*this);
}

void MastermindAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void MastermindAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MastermindAudioProcessor();
}
