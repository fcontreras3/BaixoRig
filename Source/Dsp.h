// BaixoRig - DSP em C++ puro (sem JUCE), para poder ser testado isoladamente.
#pragma once
#include <algorithm>
#include <cmath>

namespace rig {

constexpr double kPi = 3.14159265358979323846;
inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

// Filtros biquad (RBJ Audio EQ Cookbook), forma transposta II.
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }
    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void set (double nb0, double nb1, double nb2, double a0, double na1, double na2)
    {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }
    void lowPass (double sr, double f, double q = 0.7071)
    {
        const double w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highPass (double sr, double f, double q = 0.7071)
    {
        const double w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peak (double sr, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40), w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void shelf (double sr, double f, double db, bool high)
    {
        const double A = std::pow (10.0, db / 40), w = 2 * kPi * f / sr, c = std::cos (w);
        const double k = 2 * std::sqrt (A) * (std::sin (w) / 2 * std::sqrt (2.0));
        const double s = high ? -1.0 : 1.0;
        set (A * ((A + 1) - s * (A - 1) * c + k),
             s * 2 * A * ((A - 1) - s * (A + 1) * c),
             A * ((A + 1) - s * (A - 1) * c - k),
             (A + 1) + s * (A - 1) * c + k,
             s * -2 * ((A - 1) + s * (A + 1) * c),
             (A + 1) + s * (A - 1) * c - k);
    }
};

// Compressor no estilo "76": FET, realimentado, ataque muito rápido.
// Como no original, não há threshold: o Input empurra o sinal contra um limiar fixo.
struct Compressor76
{
    double sr = 48000;
    float env = 0, gr = 1, last = 0;
    float inGain = 1, outGain = 1, atk = 0, rel = 0, slope = 0.75f, mix = 1;

    void prepare (double s) { sr = s; reset(); }
    void reset() { env = 0; gr = 1; last = 0; }
    void set (float inputDb, float outputDb, float attackUs, float releaseMs, float ratio, float mix01)
    {
        inGain = dbToGain (inputDb); outGain = dbToGain (outputDb); mix = mix01;
        atk = (float) std::exp (-1.0 / (sr * attackUs * 1.0e-6));
        rel = (float) std::exp (-1.0 / (sr * releaseMs * 1.0e-3));
        slope = ratio - 1.0f; // em realimentação, ganho de laço (ratio - 1) resulta em "ratio":1
    }
    float process (float x)
    {
        const float in = x * inGain;
        const float det = std::abs (last); // detector lê a saída anterior
        const float c = det > env ? atk : rel;
        env = c * env + (1 - c) * det;
        const float over = std::max (0.0f, gainToDb (env) + 18.0f); // limiar em -18 dBFS
        // suavização extra evita instabilidade do laço com ratios altos
        const float target = dbToGain (-std::min (over * slope, 48.0f));
        const float g = target < gr ? atk : rel;
        gr = g * gr + (1 - g) * target;
        last = in * gr;
        const float wet = std::tanh (last * 0.8f) / 0.8f; // leve cor do estágio de saída
        return (wet * mix + x * (1 - mix)) * outGain;
    }
};

// Drive para baixo: graves passam limpos, só médios e agudos distorcem.
struct BassDrive
{
    double sr = 192000;
    Biquad lp1, lp2, hp1, hp2, tone, dc;
    float pre = 1, level = 1, blend = 0.5f;

    void prepare (double s) { sr = s; reset(); }
    void reset() { for (auto* f : { &lp1, &lp2, &hp1, &hp2, &tone, &dc }) f->reset(); }
    void set (float drive01, float tone01, float blend01, float levelDb, float crossHz)
    {
        lp1.lowPass (sr, crossHz); lp2.lowPass (sr, crossHz);      // Linkwitz-Riley 4a ordem
        hp1.highPass (sr, crossHz); hp2.highPass (sr, crossHz);
        tone.lowPass (sr, 900.0 * std::pow (10.0, (double) tone01)); // 900 Hz a 9 kHz
        dc.highPass (sr, 20.0);
        pre = dbToGain (6.0f + drive01 * 36.0f);
        blend = blend01; level = dbToGain (levelDb);
    }
    float process (float x)
    {
        const float low  = lp2.process (lp1.process (x));
        const float high = hp2.process (hp1.process (x));
        const float bias = 0.2f; // assimetria: harmônicos pares
        float d = std::tanh (high * pre + bias) - std::tanh (bias);
        d = tone.process (dc.process (d)) * 0.5f;
        return (low + high * (1 - blend) + d * blend) * level;
    }
};

// Amplificador: pré com saturação tipo válvula e equalizador no estilo dos cabeçotes clássicos.
struct Amp
{
    double sr = 192000;
    Biquad bass, mid, treble, loBoost, loCut, hiBoost, dc;
    float gain = 1, comp = 1, master = 1;

    void prepare (double s) { sr = s; reset(); }
    void reset() { for (auto* f : { &bass, &mid, &treble, &loBoost, &loCut, &hiBoost, &dc }) f->reset(); }
    void set (float gain01, float bassDb, float midDb, int midPos, float trebleDb,
              bool ultraLo, bool ultraHi, float masterDb)
    {
        static const double freqs[] = { 220, 450, 800, 1600, 3000 };
        gain = dbToGain (gain01 * 30.0f);
        comp = 1.0f / std::sqrt (gain);
        bass.shelf (sr, 80, bassDb, false);
        mid.peak (sr, freqs[std::clamp (midPos, 0, 4)], 0.9, midDb);
        treble.shelf (sr, 3500, trebleDb, true);
        loBoost.peak (sr, 45, 0.8, ultraLo ? 4.0 : 0.0);
        loCut.peak (sr, 500, 0.7, ultraLo ? -8.0 : 0.0);
        hiBoost.shelf (sr, 7000, ultraHi ? 8.0 : 0.0, true);
        dc.highPass (sr, 15.0);
        master = dbToGain (masterDb);
    }
    float process (float x)
    {
        const float bias = 0.15f;
        float y = std::tanh (x * gain + bias) - std::tanh (bias);
        y = dc.process (y) * comp;
        y = treble.process (mid.process (bass.process (y)));
        y = hiBoost.process (loCut.process (loBoost.process (y)));
        return std::tanh (y) * master; // estágio de potência
    }
};

// Caixas simuladas por filtros (aproximação, não é captura de caixa real).
struct Cab
{
    double sr = 48000;
    Biquad hp, bump, scoop, presence, lp1, lp2;
    int type = -1;

    void prepare (double s) { sr = s; type = -1; reset(); }
    void reset() { for (auto* f : { &hp, &bump, &scoop, &presence, &lp1, &lp2 }) f->reset(); }
    void set (int t) // 0 = 8x10, 1 = 4x10, 2 = 1x15
    {
        if (t == type) return;
        type = std::clamp (t, 0, 2);
        struct P { double hp, bumpF, bumpDb, scoopF, scoopDb, presF, presDb, lp; };
        static const P p[] = { { 55, 100, 4.0, 400, -3.0, 1800, 3.0, 4800 },
                               { 60, 120, 3.0, 500, -2.0, 2800, 4.0, 6000 },
                               { 40,  75, 4.5, 700, -3.0, 1500, 1.0, 3200 } };
        const P& c = p[type];
        hp.highPass (sr, c.hp, 0.8);
        bump.peak (sr, c.bumpF, 1.1, c.bumpDb);
        scoop.peak (sr, c.scoopF, 0.9, c.scoopDb);
        presence.peak (sr, c.presF, 1.2, c.presDb);
        lp1.lowPass (sr, c.lp, 0.54); lp2.lowPass (sr, c.lp, 1.31);
    }
    float process (float x)
    {
        return lp2.process (lp1.process (presence.process (scoop.process (bump.process (hp.process (x))))));
    }
};

} // namespace rig
