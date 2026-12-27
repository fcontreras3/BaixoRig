#include "../Source/Dsp.h"
#include <cstdio>
#include <cstdlib>

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "ok  " : "FALHA", what); if (! ok) ++failures; }

// ganho RMS em dB de uma senoide de amplitude "amp" na frequência f
template <class P> static double gainAt (P& p, double sr, double f, double amp)
{
    p.reset();
    double in = 0, out = 0;
    for (int i = 0; i < (int) (sr * 2); ++i)
    {
        const float x = (float) (amp * std::sin (2 * rig::kPi * f * i / sr));
        const float y = p.process (x);
        if (! std::isfinite (y)) { check (false, "saida finita"); std::exit (1); }
        if (i >= sr) { in += x * x; out += y * y; }
    }
    return 10 * std::log10 (out / in);
}

int main()
{
    rig::Compressor76 c; c.prepare (48000);
    for (float ratio : { 4.0f, 8.0f, 12.0f, 20.0f })
    {
        c.set (0, 0, 800, 1100, ratio, 1);
        const double a = gainAt (c, 48000, 200, 0.25), b = gainAt (c, 48000, 200, 0.5);
        std::printf ("comp %2.0f:1  entrada +6.0 dB -> saida %+.1f dB\n", ratio, 6.02 + b - a);
        check (6.02 + b - a < 3.0, "compressor reduz a dinamica");
    }
    rig::BassDrive d; d.prepare (192000); d.set (1, 0.5f, 1, 0, 250);
    const double low = gainAt (d, 192000, 50, 0.3);
    std::printf ("drive: ganho em 50 Hz %+.2f dB\n", low);
    check (std::abs (low) < 1.5, "drive preserva os graves");

    rig::Cab cab; cab.prepare (48000);
    for (int t = 0; t < 3; ++t)
    {
        cab.set (t);
        const double sub = gainAt (cab, 48000, 20, 0.3), body = gainAt (cab, 48000, 100, 0.3), top = gainAt (cab, 48000, 12000, 0.3);
        std::printf ("caixa %d: 20Hz %+.1f  100Hz %+.1f  12kHz %+.1f dB\n", t, sub, body, top);
        check (sub < body - 12 && top < body - 18, "caixa corta subgraves e agudos");
    }
    rig::Amp a; a.prepare (192000);
    a.set (1, 12, 12, 2, 12, true, true, 0);
    gainAt (a, 192000, 80, 1.0);
    a.set (0, 0, 0, 2, 0, false, false, 0);
    std::printf ("amp neutro: ganho em 500 Hz %+.1f dB\n", gainAt (a, 192000, 500, 0.1));
    check (true, "amp estavel nos extremos");
    return failures;
}
