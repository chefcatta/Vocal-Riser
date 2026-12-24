#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <vector>

// Il suono di Chef Riser, tutto calcolato "offline" (non in tempo reale): si puo quindi
// usare un riverbero a convoluzione lunghissimo e pulito invece di uno a linee di ritardo,
// che sulle voci suonava metallico.
//
//   attacco della voce -> riverbero su misura -> rovesciato -> crescendo -> filtro / stutter
//
// Il riser finisce esattamente dove parte la voce.
namespace RiserEngine
{
    using Buffer = juce::AudioBuffer<float>;

    struct Settings
    {
        float  amount = 0.6f;
        double bpm = 120.0;
        double beats = 2.0;          // durata in quarti
        bool   stereoSource = false; // voce gia stereo: si conserva la sua immagine
        bool   filter = true, stutter = true, pingPong = false;
        double stutterBeats = 0.25;  // durata di un passo in quarti
        float  stutterDepth = 0.5f;
        float  peakDb = -9.0f;
    };

    //==========================================================================
    // 1) DOVE COMINCIA LA PRIMA PAROLA
    // Cerca la prima vocale vera (suono intonato e abbastanza forte), poi torna indietro per
    // includere la consonante attaccata. Respiri, clic e fruscii prima della voce vengono saltati.
    struct Onset { int start = 0, vowel = 0, end = 0; bool voiced = false; };

    // Le sillabe della frase, in ordine: la prima e quella usata se non se ne sceglie un'altra.
    inline std::vector<Onset> findOnsets (const Buffer& in, int len, double sr, int maxCount = 16)
    {
        Onset o;
        const int hop = juce::jmax (1, (int) (0.005 * sr));
        const int win = (int) (0.030 * sr);
        const int n   = juce::jmin (len, (int) (3.0 * sr));
        const int frames = (n - win) / hop;
        o.end = juce::jmin (len, (int) (0.2 * sr));
        if (frames < 8) return { o };

        // segnale mono, e versione a ~12 kHz sotto 1 kHz per misurare l'intonazione
        std::vector<float> x ((size_t) n);
        for (int i = 0; i < n; ++i)
            x[(size_t) i] = 0.5f * (in.getSample (0, i) + in.getSample (juce::jmin (1, in.getNumChannels() - 1), i));

        const int dec = juce::jmax (1, (int) std::round (sr / 12000.0));
        const double srD = sr / dec;
        std::vector<float> d ((size_t) (n / dec + 1), 0.0f);
        {
            const float a = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 1000.0f / (float) sr);
            const float b = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 70.0f   / (float) sr);
            float s1 = 0, s2 = 0, h = 0;
            for (int i = 0; i < n; ++i)
            {
                s1 += a * (x[(size_t) i] - s1); s2 += a * (s1 - s2); h += b * (s2 - h);
                if (i % dec == 0) d[(size_t) (i / dec)] = s2 - h;
            }
        }

        const int winD = win / dec, lagMin = juce::jmax (2, (int) (srD / 900.0)), lagMax = juce::jmin (winD - 8, (int) (srD / 70.0));
        std::vector<float> db ((size_t) frames), voc ((size_t) frames);
        for (int f = 0; f < frames; ++f)
        {
            const int p = f * hop;
            double e = 0;
            for (int i = 0; i < win; ++i) e += (double) x[(size_t) (p + i)] * x[(size_t) (p + i)];
            db[(size_t) f] = (float) (10.0 * std::log10 (e / win + 1.0e-12));

            const float* s = d.data() + p / dec;
            double best = 0;
            for (int lag = lagMin; lag <= lagMax; ++lag)
            {
                double c = 0, ea = 0, eb = 0;
                for (int i = 0; i < winD - lag; ++i) { c += (double) s[i] * s[i + lag]; ea += (double) s[i] * s[i]; eb += (double) s[i + lag] * s[i + lag]; }
                if (ea > 1.0e-10 && eb > 1.0e-10) best = juce::jmax (best, c / std::sqrt (ea * eb));
            }
            voc[(size_t) f] = (float) best;
        }

        auto sorted = db;
        std::sort (sorted.begin(), sorted.end());
        const float noise = sorted[sorted.size() / 20], top = sorted[sorted.size() - 1 - sorted.size() / 50];
        const float voiceMin = juce::jmax (top - 24.0f, juce::jmin (noise + 10.0f, top - 6.0f), -62.0f);

        const auto D = [&] (int k) { return db[(size_t) juce::jlimit (0, frames - 1, k)]; };
        const auto V = [&] (int k) { return voc[(size_t) juce::jlimit (0, frames - 1, k)]; };

        std::vector<Onset> all;
        int from = 0;                                              // dove finisce la sillaba precedente
        while ((int) all.size() < maxCount)
        {
            const int need = all.empty() ? 8 : 6;                  // almeno 40 ms di vocale (30 dopo la prima)
            int nucleus = -1;
            for (int f = from, run = 0; f < frames; ++f)
            {
                run = (V (f) > 0.6f && D (f) > (all.empty() ? voiceMin : juce::jmax (voiceMin, top - 19.0f))) ? run + 1 : 0;
                if (run == need) { nucleus = f - need + 1; break; }
            }
            if (nucleus < 0) break;

            // indietro: consonante attaccata (max 160 ms, mai dentro la sillaba di prima)
            const float consMin = juce::jmax (noise + 8.0f, D (nucleus + 4) - 30.0f);
            int start = nucleus;
            for (int f = nucleus - 1, gap = 0; f >= from && nucleus - f <= 32; --f)
            {
                if (D (f) > consMin) { start = f; gap = 0; }
                else if (++gap > 3) break;
            }

            // avanti: la vocale, finche resta forte e intonata (90 - 200 ms)
            const int minV = 18, maxV = 40;
            int end = nucleus + minV;
            float mx = -200.0f;
            for (int f = nucleus; f < juce::jmin (frames, nucleus + maxV); ++f)
            {
                mx = juce::jmax (mx, D (f));
                if (f - nucleus >= minV && (V (f) < 0.5f || D (f) < mx - 9.0f)) break;
                end = juce::jmax (end, f);
            }

            Onset s;
            s.voiced = true;
            s.start  = juce::jmax (0, start * hop + win / 2 - (int) (0.010 * sr));
            s.vowel  = juce::jmax (s.start, nucleus * hop);
            s.end    = juce::jmin (len, end * hop + win / 2);
            if (s.end - s.start < (int) (0.06 * sr)) s.end = juce::jmin (len, s.start + (int) (0.06 * sr));
            // quelle tagliate dalla fine della cattura non servono
            if (all.empty() || s.start + (int) (0.13 * sr) < n) all.push_back (s);

            // la sillaba finisce davvero dove la voce si interrompe, o in un avvallamento seguito da una risalita
            int f = nucleus + 10, next = frames;
            mx = -200.0f;
            for (int k = nucleus; k < f; ++k) mx = juce::jmax (mx, D (k));
            for (; f < frames; ++f)
            {
                mx = juce::jmax (mx, D (f));
                if (V (f) < 0.5f && V (f + 1) < 0.5f) { next = f; break; }
                if (D (f) < mx - 4.0f && D (f) <= D (f - 1) && D (f) <= D (f + 1))
                {
                    float up = D (f);
                    for (int k = 1; k <= 18; ++k) up = juce::jmax (up, D (f + k));
                    if (up > D (f) + 3.0f) { next = f; break; }
                }
            }
            from = next;
            if (from >= frames - need) break;
        }
        if (! all.empty()) return all;

        // sussurrato: si parte dal primo punto forte
        int f = 0;
        while (f < frames - 1 && db[(size_t) f] < top - 12.0f) ++f;
        o.start = o.vowel = f * hop;
        o.end = juce::jmin (len, o.start + (int) (0.2 * sr));
        return { o };
    }
    inline Onset findOnset (const Buffer& in, int len, double sr) { return findOnsets (in, len, sr, 1).front(); }

    //==========================================================================
    // Filtro a stato variabile (Cytomic/Simper): stabile anche quando il taglio si muove veloce
    struct Svf
    {
        float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
        void set (double fc, double q, double sr)
        {
            g  = (float) std::tan (juce::MathConstants<double>::pi * juce::jlimit (10.0, 0.45 * sr, fc) / sr);
            k  = (float) (1.0 / q);
            a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        }
        // ritorna il passa-basso; hp riceve il passa-alto
        float process (float x, float& hp)
        {
            const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
            hp = x - k * v1 - v2;
            return v2;
        }
        float lp (float x) { float h; return process (x, h); }
        float hp (float x) { float h; process (x, h); return h; }
    };

    inline void highpass (Buffer& b, double fc, double sr, double q = 0.707)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            Svf f; f.set (fc, q, sr);
            auto* d = b.getWritePointer (ch);
            for (int i = 0; i < b.getNumSamples(); ++i) d[i] = f.hp (d[i]);
        }
    }

    //==========================================================================
    // 2) IL RIVERBERO: rumore denso che si spegne, con gli acuti che muoiono prima dei bassi.
    // Non avendo risonanze proprie non puo suonare metallico. La durata e scelta sulla lunghezza
    // del riser: cosi il crescendo parte quasi dal silenzio sia a 1/4 di battuta sia a 2 battute.
    inline std::vector<float> makeRoom (int len, double sr, double seconds, float amount, int seed)
    {
        std::vector<float> h ((size_t) len);
        juce::Random rng (seed);
        const double dropDb = 24.0 + 5.0 * amount;         // calo lungo tutto il riser
        const double decay  = std::pow (10.0, -dropDb / 20.0 / juce::jmax (0.05, seconds) / sr);
        const double attack = juce::jmin (0.080, 0.08 * seconds) * sr;
        double env = 1.0;
        Svf l1, l2; Svf hp; hp.set (110.0, 0.707, sr);
        const double fTop = 13000.0, fEnd = 3000.0 + 1500.0 * amount;
        for (int i = 0; i < len; ++i)
        {
            if ((i & 31) == 0)
            {
                const double p = juce::jmin (1.0, i / (seconds * sr));
                const double fc = fTop * std::pow (fEnd / fTop, std::pow (p, 0.6));
                l1.set (fc, 0.6, sr); l2.set (fc * 1.4, 0.6, sr);
            }
            const double a = i < attack ? 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * i / attack) : 1.0;
            // somma di 2 rumori uniformi: distribuzione morbida, senza picchi isolati
            const float r = (rng.nextFloat() + rng.nextFloat() - 1.0f);
            h[(size_t) i] = hp.hp (l2.lp (l1.lp (r))) * (float) (env * a);
            env *= decay;
        }
        double e = 0; for (auto v : h) e += (double) v * v;
        const float g = e > 0 ? (float) (1.0 / std::sqrt (e)) : 0.0f;
        for (auto& v : h) v *= g;
        return h;
    }

    // Convoluzione lineare con una sola FFT grande
    struct Convolver
    {
        explicit Convolver (int total)
        {
            int order = 4; while ((1 << order) < total) ++order;
            fft = std::make_unique<juce::dsp::FFT> (order);
            size = 1 << order;
        }
        std::vector<float> forward (const float* x, int n) const
        {
            std::vector<float> b ((size_t) size * 2, 0.0f);
            std::copy (x, x + juce::jmin (n, size), b.begin());
            fft->performRealOnlyForwardTransform (b.data(), true);
            return b;
        }
        // out += gain * IFFT (A * B)
        void multiply (const std::vector<float>& a, const std::vector<float>& b, float* out, int n, float gain) const
        {
            std::vector<float> c ((size_t) size * 2, 0.0f);
            for (int k = 0; k <= size / 2; ++k)
            {
                const auto i = (size_t) k * 2;
                c[i]     = a[i] * b[i] - a[i + 1] * b[i + 1];
                c[i + 1] = a[i] * b[i + 1] + a[i + 1] * b[i];
            }
            fft->performRealOnlyInverseTransform (c.data());
            for (int i = 0; i < n; ++i) out[i] += gain * c[(size_t) i];
        }
        std::unique_ptr<juce::dsp::FFT> fft;
        int size = 0;
    };

    // Equalizzazione automatica: porta la voce verso un bilanciamento "da disco" (meno scatola
    // e rimbombo, piu aria), qualunque sia il microfono o la vocale. Curva morbida, entro limiti.
    inline std::vector<float> balanceCurve (const std::vector<float>& X, int size, double sr, float air)
    {
        constexpr int bands = 22;                                    // terzi di ottava da 100 Hz a 12,8 kHz
        double e[bands]; double mean = 0, wsum = 0, corr[bands];
        for (int b = 0; b < bands; ++b)
        {
            const double fc = 100.0 * std::pow (2.0, b / 3.0);
            const int k0 = juce::jmax (1, (int) (fc * 0.89 * size / sr)), k1 = juce::jmax (k0 + 1, juce::jmin (size / 2, (int) (fc * 1.12 * size / sr)));
            double s = 1.0e-18;
            for (int k = k0; k < k1 && k <= size / 2; ++k) s += (double) X[(size_t) k * 2] * X[(size_t) k * 2] + (double) X[(size_t) k * 2 + 1] * X[(size_t) k * 2 + 1];
            // livello desiderato per banda: piatto fino a 400 Hz, poi -2 / -3 dB per ottava
            const double oct = std::log2 (juce::jmax (1.0, fc / 400.0));
            const double target = (fc < 160.0 ? -5.0 : 0.0) - (3.0 - 1.3 * air) * juce::jmin (oct, 3.4) ;   // sopra i 4 kHz non scende piu: aria
            e[b] = target - 10.0 * std::log10 (s);
            const double w = fc > 180.0 && fc < 3000.0 ? 1.0 : 0.0;
            mean += w * e[b]; wsum += w;
        }
        mean /= wsum;
        for (int b = 0; b < bands; ++b) corr[b] = juce::jlimit (-10.0, 13.0, 0.65 * (e[b] - mean));
        for (int pass = 0; pass < 2; ++pass)                          // smussata: niente picchi stretti
        {
            double t[bands];
            for (int b = 0; b < bands; ++b) t[b] = 0.25 * corr[juce::jmax (0, b - 1)] + 0.5 * corr[b] + 0.25 * corr[juce::jmin (bands - 1, b + 1)];
            std::copy (t, t + bands, corr);
        }
        std::vector<float> g ((size_t) size / 2 + 1);
        for (int k = 0; k <= size / 2; ++k)
        {
            const double pos = 3.0 * std::log2 (juce::jmax (1.0, k * sr / size) / 100.0);
            const int b = juce::jlimit (0, bands - 2, (int) std::floor (pos));
            const double fr = juce::jlimit (0.0, 1.0, pos - b);
            g[(size_t) k] = (float) std::pow (10.0, (corr[b] + fr * (corr[b + 1] - corr[b])) / 20.0);
        }
        return g;
    }
    inline void applyCurve (std::vector<float>& X, const std::vector<float>& g)
    {
        for (size_t k = 0; k < g.size(); ++k) { X[k * 2] *= g[k]; X[k * 2 + 1] *= g[k]; }
    }

    //==========================================================================
    // 5) STUTTER: colpi sul battere, a tempo con la fine del riser.
    // Ogni passo e una "pennata": attacco pronto, corpo, rilascio morbido; il primo di ogni quarto
    // ha un piccolo accento e nell'ultimo quarto del riser i colpi raddoppiano (rullata).
    struct StutterStep { float level = 1.0f, accent = 1.0f; int index = 0; bool last = false; };

    struct StutterClock
    {
        StutterClock (int length, double samplesPerBeat, double stepBeats) : Ls (length), beat (samplesPerBeat)
        {
            step = juce::jmax (32.0, stepBeats * samplesPerBeat);
            const double q = std::floor (0.25 * Ls / step + 1.0e-6);
            roll = stepBeats > 0.13 ? q * step : 0.0;           // 1/32 e gia il massimo: niente raddoppio
        }
        StutterStep at (int j, double sr) const
        {
            const double e = Ls - j;                            // campioni che mancano alla voce (>= 1)
            const bool inRoll = e <= roll + 0.5;
            const double per = inRoll ? step * 0.5 : step;
            const double base = inRoll ? 0.0 : roll;
            const int    k = juce::jmax (1, (int) std::ceil ((e - base) / per - 1.0e-6));
            const double left = (e - base) - (k - 1) * per;      // campioni che mancano alla fine del passo
            const double t = per - left;                         // campioni dall'inizio del passo

            StutterStep s;
            s.index = inRoll ? k : k + (int) std::round (roll / (step * 0.5));
            s.last  = inRoll ? k == 1 : (roll == 0.0 && k == 1);

            const double att = juce::jmin (0.004 * sr, per * 0.12);
            const double hold = per * 0.42, rel = per * 0.40;
            if (t < att)              s.level = (float) (0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * t / att));
            else if (t < hold)        s.level = 1.0f;
            else if (t < hold + rel)  s.level = (float) (0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * (t - hold) / rel));
            else                      s.level = 0.0f;

            const double beatsLeft = (base + k * per) / beat;    // inizio del passo, in quarti dalla voce
            const double toBeat = std::abs (beatsLeft - std::round (beatsLeft));
            const double toHalf = std::abs (beatsLeft * 2 - std::round (beatsLeft * 2));
            s.accent = toBeat < 0.01 ? 1.0f : toHalf < 0.02 ? 0.86f : 0.74f;
            return s;
        }
        int Ls; double beat, step = 1, roll = 0;
    };

    //==========================================================================
    inline void normalise (Buffer& b, float peak)
    {
        const float m = b.getMagnitude (0, b.getNumSamples());
        if (m > 1.0e-7f) b.applyGain (peak / m);
    }

    // Calcola il riser. in: frase catturata (2 canali). Ritorna false se interrotto.
    template <typename ShouldStop>
    bool render (const Buffer& in, int inLen, double sr, const Settings& s, Buffer& out, const Onset& onset, ShouldStop&& stop)
    {
        using namespace juce;
        const double spb = 60.0 / s.bpm * sr;
        const int    Ls  = jmax (256, (int) std::round (s.beats * spb));
        const double seconds = Ls / sr;
        const float  amount = jlimit (0.0f, 1.0f, s.amount);

        // per i riser brevissimi basta un pezzetto di voce
        const int seg = jmax (32, jmin (onset.end - onset.start, Ls, inLen - onset.start));
        const int cons = jlimit (0, seg, onset.vowel - onset.start);

        // --- la sillaba, ripulita: consonanti ammorbidite, niente rimbombo, bordi sfumati
        Buffer syl (2, seg);
        for (int ch = 0; ch < 2; ++ch)
        {
            syl.copyFrom (ch, 0, in, jmin (ch, in.getNumChannels() - 1), onset.start, seg);
            auto* d = syl.getWritePointer (ch);
            const int xf = (int) (0.012 * sr);
            if (onset.voiced && cons > 0)
                for (int i = 0; i < jmin (seg, cons + xf); ++i)
                    d[i] *= jmap ((float) jlimit (0.0, 1.0, (double) (i - cons + xf) / (2.0 * xf)), 0.35f, 1.0f);
            const int fi = jmin (seg / 4, (int) (0.004 * sr)), fo = jmin (seg / 2, (int) (0.050 * sr));
            for (int i = 0; i < fi; ++i) d[i] *= (float) i / (float) fi;
            for (int i = 0; i < fo; ++i) d[seg - 1 - i] *= 0.5f - 0.5f * std::cos (MathConstants<float>::pi * (float) i / (float) fo);
        }
        highpass (syl, 95.0, sr);
        normalise (syl, 0.5f);

        // rovesciata (dopo la seconda rovesciata la voce torna nel verso giusto dentro la coda)
        for (int ch = 0; ch < 2; ++ch) std::reverse (syl.getWritePointer (ch), syl.getWritePointer (ch) + seg);

        // --- eco a tempo, leggera: da movimento alla coda
        const int d1 = (int) (0.75 * spb), d2 = (int) std::round (spb);
        const float eco = 0.16f + 0.22f * amount;
        const int   total = seg + Ls;
        Buffer dry (2, total);
        dry.clear();
        for (int ch = 0; ch < 2; ++ch)
        {
            dry.copyFrom (ch, 0, syl, ch, 0, seg);
            for (int e = 1; e <= 2; ++e)
            {
                const int at = (ch == 0 || s.stereoSource ? d1 : d2) * e;
                if (at + seg < total) dry.addFrom (ch, at, syl, ch, 0, seg, std::pow (eco, (float) e));
            }
            // un velo di ottava sopra che cresce con l'intensita (letta al doppio della velocita)
            const float oct = 0.12f + 0.26f * amount;
            auto* d = dry.getWritePointer (ch);
            const auto* q = syl.getReadPointer (ch);
            for (int rep = 0; rep < 2; ++rep)
                for (int i = 0; i + 1 < seg / 2; ++i)
                    d[rep * (seg / 2) + i] += oct * 0.5f * (q[2 * i] + q[2 * i + 1])
                                              * std::sin (MathConstants<float>::pi * (float) i / (float) (seg / 2));
        }
        if (stop()) return false;

        // --- riverbero
        const int hl = total;
        Convolver cv (total + hl);
        Buffer wet (2, total);
        wet.clear();
        {
            auto hL = makeRoom (hl, sr, seconds, amount, 1201);
            const auto HL = cv.forward (hL.data(), hl);
            auto XL = cv.forward (dry.getReadPointer (0), total);
            const auto eq = balanceCurve (XL, cv.size, sr, amount);
            applyCurve (XL, eq);
            cv.multiply (XL, HL, wet.getWritePointer (0), total, 1.0f);
            if (stop()) return false;
            {
                auto hR = makeRoom (hl, sr, seconds, amount, 7717);
                const auto HR = cv.forward (hR.data(), hl);
                auto XR = cv.forward (dry.getReadPointer (1), total);
                applyCurve (XR, eq);
                cv.multiply (XR, HR, wet.getWritePointer (1), total, 1.0f);
            }
        }
        if (stop()) return false;

        // --- la coda, rovesciata: l'ultimo campione e quello subito prima della voce
        out.setSize (2, Ls);
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* w = wet.getReadPointer (ch);
            auto* o = out.getWritePointer (ch);
            for (int j = 0; j < Ls; ++j) o[j] = w[seg + Ls - 1 - j];
        }
        normalise (out, 0.5f);

        // --- filtro, larghezza, stutter, crescendo
        Svf lpA[2], lpB[2], hpA[2], side, pluck[2];
        side.set (180.0, 0.707, sr);
        const StutterClock clock (Ls, spb, s.stutterBeats);
        const float depth  = jlimit (0.0f, 1.0f, s.stutterDepth);
        const float floorG = Decibels::decibelsToGain (-5.0f) * (1.0f - depth);    // 0 % = -5 dB, 100 % = silenzio
        const float extra  = 1.0f + 9.0f * amount;                                 // crescendo aggiuntivo (dB)
        const double f0 = 900.0 * std::pow (0.35, amount);                         // il filtro parte piu chiuso se l'intensita sale
        const float panK = 1.0f - std::exp (-1.0f / (0.003f * (float) sr));       // passaggio destra/sinistra senza click
        float env = 0.0f, panL = 1.0f, panR = 1.0f;

        for (int j = 0; j < Ls; ++j)
        {
            const float p = (float) j / (float) (Ls - 1);
            float l = out.getSample (0, j), r = out.getSample (1, j);

            if (s.filter)
            {
                if ((j & 15) == 0)
                {
                    const double fc = f0 * std::pow (18000.0 / f0, std::pow ((double) p, 1.15));
                    const double fh = 60.0 * std::pow (1.0 + 4.0 * amount, (double) p);
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        lpA[ch].set (fc, 0.75 + 0.75 * amount, sr); lpB[ch].set (fc * 1.15, 0.6, sr);
                        hpA[ch].set (fh, 0.707, sr);
                    }
                }
                l = hpA[0].hp (lpB[0].lp (lpA[0].lp (l)));
                r = hpA[1].hp (lpB[1].lp (lpA[1].lp (r)));
            }
            // immagine: bassi al centro, e il riser si allarga avvicinandosi alla voce
            {
                const float m = 0.5f * (l + r);
                float sd = side.hp (0.5f * (l - r));
                if (! s.stereoSource) sd *= 0.55f + 0.65f * p;
                l = m + sd; r = m - sd;
            }

            const float cres = Decibels::decibelsToGain (-extra * std::pow (1.0f - p, 1.3f));
            float gl = cres, gr = cres;
            if (s.stutter)
            {
                const auto st = clock.at (j, sr);
                const float acc = 1.0f - (1.0f - st.accent) * (0.4f + 0.6f * depth);
                env = floorG + (acc - floorG) * st.level;
                // nel rilascio si chiudono anche gli acuti: il colpo suona "pizzicato", non tagliato
                if ((j & 7) == 0)
                {
                    const double fc = 700.0 * std::pow (24.0, 1.0 - depth * (1.0 - st.level) * 0.85);
                    pluck[0].set (fc, 0.6, sr); pluck[1].set (fc, 0.6, sr);
                }
                l = pluck[0].lp (l); r = pluck[1].lp (r);
                gl *= env; gr *= env;
                if (s.pingPong && ! st.last)
                {
                    const float away = 0.22f;                    // il lato opposto non sparisce del tutto
                    const bool left = (st.index & 1) != 0;
                    panL += panK * ((left ? 1.0f : away) - panL);
                    panR += panK * ((left ? away : 1.0f) - panR);
                }
                else { panL += panK * (1.0f - panL); panR += panK * (1.0f - panR); }
                gl *= panL; gr *= panR;
            }
            out.setSample (0, j, l * gl);
            out.setSample (1, j, r * gr);
        }

        // --- rifinitura: un po' di colla sui picchi, cosi a -9 dB il riser e piu pieno
        normalise (out, 1.0f);
        const float drive = 1.6f;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = out.getWritePointer (ch);
            for (int j = 0; j < Ls; ++j) d[j] = std::tanh (drive * d[j]);
        }

        const int fadeIn = jmin (Ls / 4, (int) (0.015 * sr)), fadeOut = jmin (Ls / 8, (int) (0.006 * sr));
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = out.getWritePointer (ch);
            for (int i = 0; i < fadeIn;  ++i) d[i]          *= 0.5f - 0.5f * std::cos (MathConstants<float>::pi * (float) i / (float) fadeIn);
            for (int i = 0; i < fadeOut; ++i) d[Ls - 1 - i] *= 0.5f - 0.5f * std::cos (MathConstants<float>::pi * (float) i / (float) fadeOut);
        }
        normalise (out, Decibels::decibelsToGain (s.peakDb));
        return ! stop();
    }
}
