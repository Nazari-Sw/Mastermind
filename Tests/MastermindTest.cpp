// Prueba offline: respuesta en frecuencia, picos, reducción, latencia, NaN y captura de la interfaz.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginEditor.h"
#include <random>
#include <cstdio>

using namespace juce;
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static void setP (AudioProcessor& p, const String& id, float v)
{
    auto* q = dynamic_cast<MastermindAudioProcessor&> (p).apvts.getParameter (id);
    q->setValueNotifyingHost (q->convertTo0to1 (v));
}

struct RunResult { float peakDb, rmsDb; bool finite; };

// Procesa una señal y mide salida (tras descartar los primeros 'skip' s)
static RunResult run (AudioProcessor& p, std::function<void (float*, float*, int, int)> gen, double fs, double secs, double skip)
{
    const int block = 512, total = (int) (secs * fs);
    AudioBuffer<float> buf (4, block); MidiBuffer m;
    double sumSq = 0; long cnt = 0; float peak = 0; bool fin = true;
    for (int pos = 0; pos < total; pos += block)
    {
        buf.clear();
        gen (buf.getWritePointer (0), buf.getWritePointer (1), pos, block);
        p.processBlock (buf, m);
        if (pos >= skip * fs)
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < block; ++i)
                {
                    const float v = buf.getSample (c, i);
                    if (! std::isfinite (v)) fin = false;
                    peak = jmax (peak, std::abs (v)); sumSq += v * v; ++cnt;
                }
    }
    return { Decibels::gainToDecibels (peak, -200.0f), (float) (10.0 * std::log10 (sumSq / jmax (1L, cnt) + 1e-20)), fin };
}

// THD en graves: seno puro a -16 dBFS RMS, mide armónicos 2..10 (Goertzel)
static double goertzel (const std::vector<float>& x, double f, double fs)
{
    const double w = 2 * MathConstants<double>::pi * f / fs, c = 2 * std::cos (w);
    double s1 = 0, s2 = 0;
    for (float v : x) { const double s0 = v + c * s1 - s2; s2 = s1; s1 = s0; }
    return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2) * 2.0 / (double) x.size();
}

static void thdTest (AudioProcessor& p, double fs)
{
    for (float f : { 45.0f, 90.0f })
        for (float amt : { 50.0f, 75.0f, 100.0f })
        {
            setP (p, "amount", amt); setP (p, "limiter", 1.0f); setP (p, "drive", 0.0f);
            p.reset(); p.prepareToPlay (fs, 512);
            const float a = Decibels::decibelsToGain (-16.0f) * std::sqrt (2.0f);
            AudioBuffer<float> b (4, 512); MidiBuffer m; std::vector<float> out;
            const int total = (int) (3 * fs);
            for (int pos = 0; pos < total; pos += 512)
            {
                b.clear();
                for (int i = 0; i < 512; ++i) b.setSample (0, i, a * (float) std::sin (2 * MathConstants<double>::pi * f * (pos + i) / fs)), b.setSample (1, i, b.getSample (0, i));
                p.processBlock (b, m);
                if (pos >= 2 * fs) for (int i = 0; i < 512; ++i) out.push_back (b.getSample (0, i));
            }
            out.resize ((size_t) (fs / f * std::floor (out.size() * f / fs)));   // número entero de ciclos
            const double h1 = goertzel (out, f, fs); double hs = 0;
            for (int k = 2; k <= 10; ++k) { const double h = goertzel (out, f * k, fs); hs += h * h; }
            auto& qp = dynamic_cast<MastermindAudioProcessor&> (p);
            std::printf ("THD %3.0f Hz amount %3.0f%%: %5.2f %%  (out %.1f dBFS, lowGR %.1f, limGR %.1f)\n", f, amt, 100.0 * std::sqrt (hs) / h1,
                         Decibels::gainToDecibels ((float) h1), qp.uiBandGr[0].exchange (0), qp.uiLimGr.exchange (0));
        }
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    const double fs = 48000.0;
    std::unique_ptr<AudioProcessor> p (createPluginFilter());
    p->enableAllBuses();
    p->setPlayConfigDetails (2, 2, fs, 512);
    p->prepareToPlay (fs, 512);
    if (getenv ("THD_ONLY")) { thdTest (*p, fs); return 0; }
    std::printf ("Latency: %d samples (%.2f ms)\n", p->getLatencySamples(), 1000.0 * p->getLatencySamples() / fs);

    // 1) Respuesta en frecuencia a nivel bajo (-40 dBFS) para Amount 0/50/100, limitador off
    setP (*p, "limiter", 0.0f);
    for (float amt : { 0.0f, 50.0f, 100.0f })
    {
        setP (*p, "amount", amt);
        std::printf ("Amount %3.0f%%  -40 dBFS sine gain:", amt);
        for (float f : { 30.f, 60.f, 120.f, 300.f, 1000.f, 3000.f, 6000.f, 10000.f, 16000.f })
        {
            p->reset(); p->prepareToPlay (fs, 512);
            const float a = Decibels::decibelsToGain (-40.0f);
            auto r = run (*p, [&] (float* l, float* rr, int pos, int n) { for (int i = 0; i < n; ++i) l[i] = rr[i] = a * std::sin (2 * MathConstants<double>::pi * f * (pos + i) / fs); }, fs, 1.0, 0.5);
            std::printf (" %g:%+.1f", f, r.rmsDb - (-40.0f - 3.01f));
        }
        std::printf ("\n");
    }

    // 2) Ruido rosa-ish a -16 dBFS RMS con transitorios: picos, GR, NaN
    std::mt19937 rng (1); std::normal_distribution<float> nd (0, 1);
    auto music = [&] (float* l, float* r, int pos, int n)
    {
        static float b0 = 0, b1 = 0, b2 = 0;
        for (int i = 0; i < n; ++i)
        {
            const float w = nd (rng);
            b0 = 0.99765f * b0 + w * 0.0990460f; b1 = 0.96300f * b1 + w * 0.2965164f; b2 = 0.57000f * b2 + w * 1.0526913f;
            float pink = (b0 + b1 + b2 + w * 0.1848f) * 0.05f;
            const int t = (pos + i) % 24000;                      // bombo cada 0.5 s
            const float kick = t < 6000 ? 0.9f * std::exp (-t / 1500.0f) * std::sin (2 * MathConstants<float>::pi * 55.0f * t / 48000.0f) : 0.0f;
            l[i] = pink + kick; r[i] = 0.8f * pink + kick + 0.03f * nd (rng);
        }
    };
    auto inR = run (*p, music, fs, 0.0, 0.0); (void) inR;
    // nivel de entrada de referencia
    {
        AudioBuffer<float> b (2, 48000 * 4); music (b.getWritePointer (0), b.getWritePointer (1), 0, b.getNumSamples());
        double s = 0; float pk = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) { s += b.getSample (c, i) * b.getSample (c, i); pk = jmax (pk, std::abs (b.getSample (c, i))); }
        std::printf ("Test input: RMS %.1f dBFS, peak %.1f dBFS\n", 10 * std::log10 (s / (2.0 * b.getNumSamples())), Decibels::gainToDecibels (pk));
    }
    auto& qp = dynamic_cast<MastermindAudioProcessor&> (*p);
    for (bool lim : { false, true })
        for (float amt : { 0.0f, 50.0f, 100.0f })
            for (float drive : { 0.0f, 12.0f })
            {
                if (! lim && drive > 0) continue;
                setP (*p, "limiter", lim ? 1.0f : 0.0f); setP (*p, "amount", amt); setP (*p, "drive", drive); setP (*p, "ceiling", -0.3f);
                p->reset(); p->prepareToPlay (fs, 512);
                for (auto& g : qp.uiBandGr) g.store (0); qp.uiLimGr.store (0);
                auto r = run (*p, music, fs, 4.0, 1.0);
                std::printf ("lim=%d amt=%3.0f drive=%4.1f -> out peak %+.2f dBFS, RMS %.1f, GR L/M/H %.1f/%.1f/%.1f, limGR %.1f, finite=%d\n",
                             lim, amt, drive, r.peakDb, r.rmsDb, qp.uiBandGr[0].load(), qp.uiBandGr[1].load(), qp.uiBandGr[2].load(), qp.uiLimGr.load(), r.finite);
            }

    // 3) Impulso: comprueba latencia real (amount 0, limiter off)
    {
        setP (*p, "limiter", 0.0f); setP (*p, "amount", 0.0f);
        p->reset(); p->prepareToPlay (fs, 512);
        AudioBuffer<float> b (4, 512); MidiBuffer m; int found = -1; float best = 0;
        for (int blk = 0; blk < 8; ++blk)
        {
            b.clear(); if (blk == 1) { b.setSample (0, 0, 0.5f); b.setSample (1, 0, 0.5f); }
            p->processBlock (b, m);
            for (int i = 0; i < 512; ++i) if (std::abs (b.getSample (0, i)) > best) { best = std::abs (b.getSample (0, i)); found = blk * 512 + i - 512; }
        }
        std::printf ("Impulse peak at %d samples after input (reported latency %d)\n", found, p->getLatencySamples());
    }

    // 4) Captura de la interfaz
    {
        setP (*p, "limiter", 1.0f); setP (*p, "amount", 65.0f);
        p->reset(); p->prepareToPlay (fs, 512);
        run (*p, music, fs, 1.5, 0.0);
        std::unique_ptr<AudioProcessorEditor> ed (p->createEditor());
        for (int k = 0; k < 6; ++k) { run (*p, music, fs, 0.05, 0.0); ed->resized(); Thread::sleep (40); dynamic_cast<MastermindAudioProcessorEditor*> (ed.get())->pollMeters(); }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        File out ("/home/claude/mastermind_ui.png"); out.deleteFile();
        FileOutputStream os (out); PNGImageFormat png; png.writeImageToStream (img, os);
        std::printf ("UI snapshot %dx%d\n", img.getWidth(), img.getHeight());
        ed.reset();
    }
    p->releaseResources();
    return 0;
}
