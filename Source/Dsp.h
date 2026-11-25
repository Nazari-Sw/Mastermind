#pragma once

// Bloques DSP de Mastermind (sin asignaciones de memoria en el hilo de audio).

#include <cmath>
#include <vector>
#include <algorithm>

namespace qk
{
constexpr double pi = 3.14159265358979323846;

inline float dbToGain (float db)   { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)    { return 20.0f * std::log10 (std::max (g, 1.0e-7f)); }

//==============================================================================
// Biquad RBJ (forma transpuesta directa II), hasta 2 canales.
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1[2] {}, z2[2] {};

    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }

    inline float process (int ch, float xf) noexcept
    {
        const double x = xf;
        const double y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return (float) y;
    }

    void setNormalised (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }

    void peak (double fs, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * pi * f / fs;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q);
        setNormalised (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }

    void lowShelf (double fs, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * pi * f / fs;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q), s = 2.0 * std::sqrt (A) * al;
        setNormalised (A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s),
                       (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
    }

    void highShelf (double fs, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * pi * f / fs;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q), s = 2.0 * std::sqrt (A) * al;
        setNormalised (A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
                       (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s);
    }

    void lowPass (double fs, double f, double q)
    {
        const double w = 2.0 * pi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        setNormalised ((1 - c) * 0.5, 1 - c, (1 - c) * 0.5, 1 + al, -2 * c, 1 - al);
    }

    void highPass (double fs, double f, double q)
    {
        const double w = 2.0 * pi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        setNormalised ((1 + c) * 0.5, -(1 + c), (1 + c) * 0.5, 1 + al, -2 * c, 1 - al);
    }
};

//==============================================================================
// Saturación tipo válvula: asimétrica (armónicos pares + impares),
// ganancia unitaria para señales pequeñas.
inline float tubeShape (float x, float drive, float bias) noexcept
{
    const float t0 = std::tanh (bias);
    const float norm = 1.0f / (drive * (1.0f - t0 * t0));
    return (std::tanh (drive * x + bias) - t0) * norm;
}

//==============================================================================
// Compresor de una banda: calcula la reducción en dB (rodilla suave,
// suavizado de ataque/release en el dominio logarítmico).
struct BandComp
{
    float att = 0.0f, rel = 0.0f, state = 0.0f;

    void prepare (double fs, float attackMs, float releaseMs)
    {
        att = (float) std::exp (-1.0 / (0.001 * attackMs * fs));
        rel = (float) std::exp (-1.0 / (0.001 * releaseMs * fs));
        state = 0.0f;
    }

    // Devuelve la ganancia en dB (<= 0)
    inline float process (float detectorLin, float thrDb, float ratio, float kneeDb) noexcept
    {
        const float xDb = gainToDb (detectorLin);
        const float over = xDb - thrDb;
        const float slope = 1.0f / ratio - 1.0f;
        float gr;
        if (2.0f * over < -kneeDb)               gr = 0.0f;
        else if (2.0f * std::abs (over) <= kneeDb) { const float t = over + kneeDb * 0.5f; gr = slope * t * t / (2.0f * kneeDb); }
        else                                     gr = slope * over;

        const float coef = gr < state ? att : rel;
        state = gr + coef * (state - gr);
        return state;
    }
};

//==============================================================================
// Limitador brickwall con lookahead: mantiene el mínimo de ganancia en una
// ventana de L+1 muestras y lo promedia en L muestras, con la señal retrasada
// L muestras; así la ganancia ya llegó a su valor cuando el pico pasa.
// Release adaptativo: corto con picos aislados, más largo si limita mucho rato.
struct Limiter
{
    int L = 64, numCh = 2;
    std::vector<float> delay[2], hold, box;
    int dPos = 0, hPos = 0, bPos = 0;
    double boxSum = 0.0;
    float relState = 1.0f, grAvgDb = 0.0f, grAvgCoef = 0.0f;
    double fs = 44100.0;

    void prepare (double sampleRate, int channels)
    {
        fs = sampleRate;
        numCh = std::min (2, std::max (1, channels));
        L = std::max (1, (int) std::round (0.0015 * fs));
        for (auto& d : delay) d.assign ((size_t) L, 0.0f);
        hold.assign ((size_t) L + 1, 1.0f);
        box.assign ((size_t) L, 1.0f);
        boxSum = (double) L;
        dPos = hPos = bPos = 0;
        relState = 1.0f;
        grAvgDb = 0.0f;
        grAvgCoef = (float) std::exp (-1.0 / (0.4 * fs));
    }

    int getLatency() const { return L; }

    // Procesa en sitio. Devuelve la máxima reducción del bloque (dB, positiva).
    float process (float* const* ch, int n, float ceiling, bool active) noexcept
    {
        // Release adaptativo calculado una vez por bloque
        const float relMs = 40.0f + 260.0f * std::min (1.0f, grAvgDb / 6.0f);
        const float relCoef = (float) std::exp (-1.0 / (0.001 * relMs * fs));
        float maxGr = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            float peak = 0.0f;
            for (int c = 0; c < numCh; ++c) peak = std::max (peak, std::abs (ch[c][i]));
            const float g = (active && peak > ceiling) ? ceiling / peak : 1.0f;

            hold[(size_t) hPos] = g;
            if (++hPos > L) hPos = 0;
            float hmin = 1.0f;
            for (float v : hold) hmin = std::min (hmin, v);

            boxSum += (double) hmin - (double) box[(size_t) bPos];
            box[(size_t) bPos] = hmin;
            if (++bPos >= L) bPos = 0;
            const float s = (float) (boxSum / (double) L);

            if (s < relState) relState = s;
            else              relState = s + relCoef * (relState - s);

            for (int c = 0; c < numCh; ++c)
            {
                const float delayed = delay[c][(size_t) dPos];
                delay[c][(size_t) dPos] = ch[c][i];
                float y = delayed * relState;
                if (active) y = std::clamp (y, -ceiling, ceiling); // seguro final
                ch[c][i] = y;
            }
            if (++dPos >= L) dPos = 0;

            const float grDb = -gainToDb (relState);
            grAvgDb = grDb + grAvgCoef * (grAvgDb - grDb);
            maxGr = std::max (maxGr, grDb);
        }

        // Evita deriva numérica de la suma acumulada
        double sum = 0.0;
        for (float v : box) sum += v;
        boxSum = sum;
        return maxGr;
    }
};
} // namespace qk
