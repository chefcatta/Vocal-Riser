#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "RiserEngine.h"

namespace
{
    const double      barsTable[]   = { 0.25, 0.5, 1.0, 2.0 };           // durata in battute
    const char* const lengthNames[] = { "1-4bar", "1-2bar", "1bar", "2bar" };
    const char* const renderParams[] = { "amount", "length", "filterOn", "stutOn",
                                         "stutRate", "stutDepth", "pingPong" };
    constexpr float thresholdGain = 0.0056f; // ~ -45 dBFS: da qui parte la registrazione
}

//==============================================================================
// Thread che calcola il riser: riceve le richieste e tiene sempre solo l'ultima
class RiserRenderThread : public juce::Thread
{
public:
    explicit RiserRenderThread (VocalRiserAudioProcessor& p) : juce::Thread ("ChefRiser render"), owner (p) {}

    void request() { pending.store (true); notify(); }

    void run() override
    {
        while (! threadShouldExit())
        {
            if (pending.exchange (false))
                owner.renderRiser();
            else
                wait (-1);
        }
    }

private:
    VocalRiserAudioProcessor& owner;
    std::atomic<bool> pending { false };
};

//==============================================================================
VocalRiserAudioProcessor::VocalRiserAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pAmount   = apvts.getRawParameterValue ("amount");
    pLength   = apvts.getRawParameterValue ("length");
    pFilterOn = apvts.getRawParameterValue ("filterOn");
    pStutOn   = apvts.getRawParameterValue ("stutOn");
    pStutRate = apvts.getRawParameterValue ("stutRate");
    pStutDepth = apvts.getRawParameterValue ("stutDepth");
    pPingPong  = apvts.getRawParameterValue ("pingPong");

    for (auto* id : renderParams)
        apvts.addParameterListener (id, this);

    renderThread = std::make_unique<RiserRenderThread> (*this);
    renderThread->startThread (juce::Thread::Priority::normal);
}

VocalRiserAudioProcessor::~VocalRiserAudioProcessor()
{
    closePreviewDevice();

    renderThread->signalThreadShouldExit();
    renderThread->notify();
    renderThread->stopThread (4000);

    for (auto* id : renderParams)
        apvts.removeParameterListener (id, this);
}

juce::AudioProcessorValueTreeState::ParameterLayout VocalRiserAudioProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "amount", 1 }, "Intensita",
                                                        NormalisableRange<float> (0.0f, 1.0f), 0.6f,
                                                        AudioParameterFloatAttributes().withStringFromValueFunction (
                                                            [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "length", 1 }, "Durata",
                                                         StringArray { "1/4 BAR", "1/2 BAR", "1 BAR", "2 BAR" }, 1));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "filterOn", 1 }, "Filtro",  true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "stutOn", 1 },   "Stutter", false));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "stutRate", 1 }, "Timing Stutter",
                                                         StringArray { "1/4", "1/8", "1/16", "1/32" }, 2));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "stutDepth", 1 }, "Quantita Stutter",
                                                        NormalisableRange<float> (0.0f, 1.0f), 0.5f,
                                                        AudioParameterFloatAttributes().withStringFromValueFunction (
                                                            [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "pingPong", 1 }, "Stutter Ping Pong", false));

    return { p.begin(), p.end() };
}

bool VocalRiserAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

void VocalRiserAudioProcessor::prepareToPlay (double sampleRate, int)
{
    {
        const juce::ScopedLock sl (captureLock);

        // Logic richiama prepareToPlay spesso (cambio buffer, bounce...): la cattura
        // si conserva, si riparte da zero solo se cambia la frequenza di campionamento.
        const bool srChanged = std::abs (sampleRate - sr) > 0.5 || captureMax == 0;
        if (srChanged)
        {
            // la frase catturata non si perde: viene convertita alla nuova frequenza
            const int idx = publishedIdx.load();
            if (restored == nullptr && idx >= 0 && captureLens[(size_t) idx] > 0)
            {
                auto r = std::make_unique<RestoredCapture>();
                const int chans = juce::jlimit (1, 2, captureChans[(size_t) idx]), len = captureLens[(size_t) idx];
                r->audio.setSize (chans, len);
                for (int ch = 0; ch < chans; ++ch)
                    r->audio.copyFrom (ch, 0, captures[(size_t) idx], ch, 0, len);
                r->sr = sr; r->bpm = captureBpms[(size_t) idx]; r->syllable = syllable.load();
                restored = std::move (r);
            }

            sr = sampleRate;
            captureMax = (int) (captureSeconds * sr);
            for (auto& c : captures) { c.setSize (2, captureMax); c.clear(); }
            captureLens = { 0, 0 };
            writeIdx = 0;
            publishedIdx.store (-1);
            renderReady.store (false);
            sourceStereo.store (-1);
            {
                const juce::SpinLock::ScopedLockType lock (previewLock);
                previewBuf.reset();
                previewPos.store (0);
            }
        }

        int ringSize = 1;
        while (ringSize < (int) (0.12 * sr)) ringSize <<= 1;
        for (auto& r : preRing) r.assign ((size_t) ringSize, 0.0f);
        ringMask = ringSize - 1;
        ringPos = 0;
        prerollLen = (int) (0.08 * sr);            // cosi non si perde una "s" o una "f" che entra piano
        recLen = 0;
        silenceCount = 0;
        wasPlaying = false;
        if (captureState.load() == stateRecording)
            captureState.store (stateArmed);

        applyRestoredCapture();
    }
    paramsDirty.store (true);
}

//==============================================================================
void VocalRiserAudioProcessor::finishCapture (int& state)
{
    // senza contare il silenzio finale e il pre-roll
    if (recLen - silenceCount - prerollLen < (int) (0.10 * sr))
    {
        state = stateArmed; // un clic o un colpo, non una voce: resta in ascolto
        return;
    }

    captureLens[(size_t) writeIdx] = recLen;
    publishedIdx.store (writeIdx);
    writeIdx ^= 1;
    syllable.store (0);
    captureCounter.fetch_add (1);
    state = stateIdle;
}

void VocalRiserAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    lastProcessMs.store (juce::Time::getMillisecondCounter());

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int n      = buffer.getNumSamples();
    for (int ch = numIn; ch < numOut; ++ch) buffer.clear (ch, 0, n);

    const int numCh = juce::jmin (2, numIn, buffer.getNumChannels());
    if (numCh == 0 || n == 0 || captureMax == 0) return;

    double bpm = 120.0;
    bool playing = false, hasTransport = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) { bpm = *b; hostBpm.store (juce::jlimit (40.0, 300.0, bpm)); }
            if (auto ts = pos->getTimeSignature())
                if (ts->numerator > 0 && ts->denominator > 0)
                    hostBarBeats.store (juce::jlimit (1.0, 16.0, 4.0 * ts->numerator / ts->denominator));
            playing = pos->getIsPlaying();
            hasTransport = true;
        }
    bpm = juce::jlimit (40.0, 300.0, bpm);

    hostPlaying.store (playing);

    int state = captureState.load();
    int stateSeen = state;
    if (clearRequested.exchange (false))
    {
        recLen = 0;
        silenceCount = 0;
    }

    if (! playing && wasPlaying && state == stateRecording)
        finishCapture (state);

    wasPlaying = playing;

    // --- Cattura (l'audio passa inalterato) ---------------------------------
    auto& cap = captures[(size_t) writeIdx];
    const int silenceMax = (int) (0.8 * sr);

    for (int i = 0; i < n; ++i)
    {
        float peak = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float x = buffer.getSample (ch, i);
            preRing[(size_t) ch][(size_t) ringPos] = x;
            peak = juce::jmax (peak, std::abs (x));
        }
        ringPos = (ringPos + 1) & ringMask;

        if (state == stateArmed && peak > thresholdGain && (playing || ! hasTransport))
        {
            recLen = 0;
            silenceCount = 0;
            for (int k = 0; k < prerollLen; ++k)
            {
                const int rp = (ringPos - prerollLen + k + ringMask + 1) & ringMask;
                for (int ch = 0; ch < numCh; ++ch)
                    cap.setSample (ch, recLen, preRing[(size_t) ch][(size_t) rp]);
                ++recLen;
            }
            captureChans[(size_t) writeIdx] = numCh;
            captureBpms[(size_t) writeIdx]  = bpm;
            state = stateRecording;
        }
        else if (state == stateRecording)
        {
            for (int ch = 0; ch < numCh; ++ch)
                cap.setSample (ch, recLen, buffer.getSample (ch, i));
            ++recLen;

            silenceCount = peak > thresholdGain ? 0 : silenceCount + 1;
            if (recLen >= captureMax || silenceCount > silenceMax)
                finishCapture (state);
        }
    }

    // Se intanto e stato premuto "Nuova voce", vale il pulsante
    captureState.compare_exchange_strong (stateSeen, state);

    // --- Anteprima in loop: solo quando il trasporto della DAW e fermo -------
    bool playingPreview = false;
    if (previewLoop.load() && editorOpen.load() && ! playing && ! usingPreviewDevice.load())
    {
        const juce::SpinLock::ScopedTryLockType lock (previewLock);
        if (lock.isLocked() && previewBuf != nullptr && previewBuf->getNumSamples() > 0)
        {
            const int len = previewBuf->getNumSamples();

            int pos = previewPos.load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i)
            {
                if (pos >= len) pos = 0;
                for (int ch = 0; ch < numOut; ++ch)
                    buffer.addSample (ch, i, previewBuf->getSample (juce::jmin (ch, 1), pos));
                ++pos;
            }
            previewPos.store (pos, std::memory_order_relaxed);
            playingPreview = true;
            previewProgress.store (juce::jmin (1.0f, (float) pos / (float) len));
        }
    }
    else
    {
        previewPos.store (0, std::memory_order_relaxed); // al prossimo stop riparte dall'inizio
    }
    previewPlaying.store (playingPreview);
}

//==============================================================================
void VocalRiserAudioProcessor::clearCapture()
{
    captureEpoch.fetch_add (1);
    clearRequested.store (true);
    captureState.store (stateArmed);        // subito in ascolto della prossima frase
    syllable.store (0);
    {
        const juce::ScopedLock sl (captureLock);
        publishedIdx.store (-1);
        captureLens = { 0, 0 };
        restored.reset();
    }
    {
        const juce::ScopedLock sl (resultLock);
        rendered.reset();
        peaks.reset();
        phrase.reset();
        renderInfo = {};
        renderedFile = juce::File();
    }
    std::unique_ptr<juce::AudioBuffer<float>> old;
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);
        std::swap (old, previewBuf);
        previewPos.store (0);
    }
    renderReady.store (false);
    sourceStereo.store (-1);
    renderGeneration.fetch_add (1);
}

//==============================================================================
struct VocalRiserAudioProcessor::PreviewDeviceCallback : public juce::AudioIODeviceCallback
{
    explicit PreviewDeviceCallback (VocalRiserAudioProcessor& p) : owner (p) {}

    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override
    {
        owner.renderPreviewToDevice (out, numOut, numSamples, deviceSr);
    }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { deviceSr = d->getCurrentSampleRate(); }
    void audioDeviceStopped() override {}

    VocalRiserAudioProcessor& owner;
    double deviceSr = 44100.0;
};

void VocalRiserAudioProcessor::setPreviewLoop (bool shouldLoop)
{
    previewLoop.store (shouldLoop);
    if (shouldLoop) openPreviewDevice();
    else            closePreviewDevice();
}

// Finestra chiusa = loop muto (non c'e modo di spegnerlo); riaprendola riprende
void VocalRiserAudioProcessor::setEditorOpen (bool open)
{
    if (open && previewLoop.load()) openPreviewDevice();
    else if (! open)                closePreviewDevice();
    editorOpen.store (open);
}

void VocalRiserAudioProcessor::openPreviewDevice()
{
    if (previewDevice != nullptr) return;

    auto dm = std::make_unique<juce::AudioDeviceManager>();
    const auto err = dm->initialiseWithDefaultDevices (0, 2);    // solo uscita: nessuna richiesta del microfono
    if (err.isNotEmpty() || dm->getCurrentAudioDevice() == nullptr)
    {
        usingPreviewDevice.store (false);                        // si torna all'audio della DAW
        return;
    }
    devicePos = 0.0;
    deviceLastLen = 0;
    deviceLast[0] = deviceLast[1] = deviceOffset[0] = deviceOffset[1] = 0.0f;
    previewCallback = std::make_unique<PreviewDeviceCallback> (*this);
    dm->addAudioCallback (previewCallback.get());
    previewDevice = std::move (dm);
    usingPreviewDevice.store (true);
}

void VocalRiserAudioProcessor::closePreviewDevice()
{
    usingPreviewDevice.store (false);
    devicePlaying.store (false);
    if (previewDevice != nullptr)
    {
        previewDevice->removeAudioCallback (previewCallback.get());
        previewDevice->closeAudioDevice();
        previewDevice.reset();
    }
    previewCallback.reset();
}

void VocalRiserAudioProcessor::renderPreviewToDevice (float* const* out, int numOut, int numSamples, double deviceSampleRate)
{
    for (int ch = 0; ch < numOut; ++ch)
        if (out[ch] != nullptr) juce::FloatVectorOperations::clear (out[ch], numSamples);

    // Niente click quando il loop parte, si ferma o cambia riser: la differenza tra l'ultimo
    // campione suonato e il primo nuovo viene assorbita in pochi millisecondi.
    const float fall = std::exp (-1.0f / (0.004f * (float) juce::jmax (8000.0, deviceSampleRate)));
    auto smooth = [&]
    {
        for (int ch = 0; ch < juce::jmin (numOut, 2); ++ch)
        {
            if (out[ch] == nullptr || numSamples <= 0) continue;
            float& last = deviceLast[ch];
            float& off  = deviceOffset[ch];
            if (deviceJump) off = last - out[ch][0];
            for (int i = 0; i < numSamples; ++i) { out[ch][i] += off; off *= fall; }
            if (std::abs (off) < 1.0e-6f) off = 0.0f;
            last = out[ch][numSamples - 1];
        }
        deviceJump = false;
    };

    // DAW ferma = l'host non sta suonando, oppure non chiama piu il plugin da un po'
    const bool dawStopped = ! hostPlaying.load()
                         || juce::Time::getMillisecondCounter() - lastProcessMs.load() > 150;

    if (! previewLoop.load() || ! dawStopped)
    {
        deviceJump = devicePlaying.exchange (false);
        devicePos = 0.0;                    // alla prossima pausa riparte dall'inizio
        smooth();
        return;
    }

    const juce::SpinLock::ScopedTryLockType lock (previewLock);
    if (! lock.isLocked() || previewBuf == nullptr || previewBuf->getNumSamples() < 2)
    {
        deviceJump = devicePlaying.exchange (false);
        smooth();
        return;
    }
    const int gen = previewGeneration;
    deviceJump = ! devicePlaying.load() || gen != deviceLastGen;
    deviceLastGen = gen;

    const int len = previewBuf->getNumSamples();
    if (deviceLastLen > 0 && len != deviceLastLen)
        devicePos *= (double) len / (double) deviceLastLen;     // nuovo riser: stessa posizione in proporzione
    deviceLastLen = len;

    const double ratio = previewSr.load() / juce::jmax (1.0, deviceSampleRate);
    const double cycle = (double) len;
    const float* src[2] = { previewBuf->getReadPointer (0), previewBuf->getReadPointer (juce::jmin (1, previewBuf->getNumChannels() - 1)) };

    for (int i = 0; i < numSamples; ++i)
    {
        while (devicePos >= cycle) devicePos -= cycle;
        {
            const int    k = juce::jmin (len - 2, (int) devicePos);
            const float  f = (float) juce::jmin (1.0, devicePos - (double) k);
            for (int ch = 0; ch < juce::jmin (numOut, 2); ++ch)
                if (out[ch] != nullptr)
                    out[ch][i] = src[ch][k] + f * (src[ch][k + 1] - src[ch][k]);
            if (numOut == 1 && out[0] != nullptr)                 // uscita mono
                out[0][i] = 0.5f * (out[0][i] + src[1][k] + f * (src[1][k + 1] - src[1][k]));
        }
        devicePos += ratio;
    }
    previewProgress.store (juce::jmin (1.0f, (float) (devicePos / (double) len)));
    devicePlaying.store (true);
    smooth();
}

void VocalRiserAudioProcessor::setSyllable (int index)
{
    index = juce::jlimit (0, 15, index);
    if (syllable.exchange (index) != index) paramsDirty.store (true);
}

std::shared_ptr<const VocalRiserAudioProcessor::Phrase> VocalRiserAudioProcessor::getPhrase() const
{
    const juce::ScopedLock sl (resultLock);
    return phrase;
}

void VocalRiserAudioProcessor::requestRenderIfNeeded()
{
    if (! hasCapture()) return;

    const int counter = captureCounter.load();
    const bool newCapture = counter != lastRequestedCounter;
    // se cambia il tempo della sessione (a DAW ferma) il riser si riadatta
    const bool tempoChanged = renderReady.load() && ! hostPlaying.load() && hostBpm.load() > 0.0
                              && (std::abs (hostBpm.load() - renderedBpm.load()) > 0.01
                                  || std::abs (hostBarBeats.load() - renderedBarBeats.load()) > 0.01);
    if (paramsDirty.exchange (false) || newCapture || tempoChanged)
    {
        lastRequestedCounter = counter;
        static_cast<RiserRenderThread*> (renderThread.get())->request();
    }
}

std::shared_ptr<const std::vector<float>> VocalRiserAudioProcessor::getPeaks() const
{
    const juce::ScopedLock sl (resultLock);
    return peaks;
}

juce::String VocalRiserAudioProcessor::getRenderInfo() const
{
    const juce::ScopedLock sl (resultLock);
    return renderInfo;
}

void VocalRiserAudioProcessor::renderRiser()
{
    using namespace juce;

    const int epoch = captureEpoch.load();
    constexpr float outputPeakDb = -9.0f;   // livello di uscita del riser

    // Copia locale della cattura: da qui in poi il render non tocca piu i buffer dell'audio thread
    AudioBuffer<float> cap;
    int capLen = 0, capCh = 1;
    double bpm = 120.0, rate = 44100.0;
    {
        const ScopedLock sl (captureLock);
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            const int before = captureCounter.load();
            const int idx = publishedIdx.load();
            if (idx < 0) return;
            capLen = jmin (captureLens[(size_t) idx], captures[(size_t) idx].getNumSamples());
            capCh  = jlimit (1, 2, captureChans[(size_t) idx]);
            bpm    = captureBpms[(size_t) idx];
            rate   = sr;
            if (capLen <= 0) return;
            cap.setSize (2, capLen, false, false, true);
            for (int ch = 0; ch < 2; ++ch)
                cap.copyFrom (ch, 0, captures[(size_t) idx], jmin (ch, capCh - 1), 0, capLen);
            if (captureCounter.load() == before) break;   // nessuna nuova cattura durante la copia
        }
    }

    // tempo e battuta attuali della sessione (non quelli del momento della cattura)
    if (hostBpm.load() > 0.0) bpm = hostBpm.load();
    const double barBeats = hostBarBeats.load();
    renderedBpm.store (bpm);
    renderedBarBeats.store (barBeats);

    // Sorgente stereo o mono? (una traccia stereo con L = R conta come mono)
    bool srcStereo = false;
    if (capCh >= 2)
    {
        const float* l = cap.getReadPointer (0);
        const float* r = cap.getReadPointer (1);
        double sum = 0.0, diff = 0.0;
        for (int j = 0; j < capLen; ++j)
        {
            sum  += (double) (l[j] + r[j]) * (l[j] + r[j]);
            diff += (double) (l[j] - r[j]) * (l[j] - r[j]);
        }
        srcStereo = diff > sum * 0.001; // differenza oltre -30 dB
    }

    static constexpr double stutBeats[] = { 1.0, 0.5, 0.25, 0.125 };   // 1/4, 1/8, 1/16, 1/32
    const int lenIdx = jlimit (0, 3, (int) pLength->load());

    RiserEngine::Settings st;
    st.amount       = pAmount->load();
    st.bpm          = bpm;
    st.beats        = barsTable[lenIdx] * barBeats;
    st.filter       = pFilterOn->load() > 0.5f;
    st.stutter      = pStutOn->load()   > 0.5f;
    st.stutterBeats = stutBeats[jlimit (0, 3, (int) pStutRate->load())];
    st.stutterDepth = pStutDepth->load();
    st.pingPong     = st.stutter && pPingPong->load() > 0.5f;
    st.peakDb       = outputPeakDb;
    st.stereoSource = srcStereo;                  // l'uscita e sempre stereo

    AudioBuffer<float> out;
    const auto onsets = RiserEngine::findOnsets (cap, capLen, rate);
    const int  which  = jlimit (0, (int) onsets.size() - 1, syllable.load());
    const auto onset  = onsets[(size_t) which];
    if (! RiserEngine::render (cap, capLen, rate, st, out, onset,
                               [this, epoch] { return captureEpoch.load() != epoch || renderThread->threadShouldExit(); }))
        return;
    const int Ls = out.getNumSamples();

    // 8) Forma d'onda per l'interfaccia
    constexpr int bins = 640;
    auto newPeaks = std::make_shared<std::vector<float>> (bins, 0.0f);
    for (int b = 0; b < bins; ++b)
    {
        const int s0 = (int) ((int64) b * Ls / bins);
        const int s1 = jmax (s0 + 1, (int) ((int64) (b + 1) * Ls / bins));
        float m = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            m = jmax (m, out.getMagnitude (ch, s0, s1 - s0));
        (*newPeaks)[(size_t) b] = m;
    }

    // la frase in piccolo, con le sillabe da scegliere
    auto newPhrase = std::make_shared<Phrase>();
    {
        constexpr int pbins = 400;
        // si mostra fino a poco dopo l'ultima sillaba
        const int shown = jlimit (1, capLen, onsets.back().end + (int) (0.15 * rate));
        const int first = jlimit (0, shown - 1, onsets.front().start - (int) (0.05 * rate));
        const int span  = jmax (1, shown - first);
        for (int b = 0; b < pbins; ++b)
        {
            const int s0 = first + (int) ((int64) b * span / pbins), s1 = jmin (capLen, first + (int) ((int64) (b + 1) * span / pbins));
            newPhrase->peaks.push_back (s1 > s0 ? jmax (cap.getMagnitude (0, s0, s1 - s0), cap.getMagnitude (1, s0, s1 - s0)) : 0.0f);
        }
        for (size_t k = 0; k < onsets.size(); ++k)
        {
            const int e = k + 1 < onsets.size() ? jmin (onsets[k + 1].start, onsets[k].end + (int) (0.25 * rate)) : shown;
            newPhrase->syllables.emplace_back ((float) (onsets[k].start - first) / (float) span, (float) (e - first) / (float) span);
        }
        newPhrase->selected = which;
    }

    // 9) Pubblica il risultato (a meno che nel frattempo non sia stato premuto RESET)
    if (captureEpoch.load() != epoch)
        return;
    sourceStereo.store (srcStereo ? 1 : 0);
    renderedBeats.store (st.beats);
    previewSr.store (rate);
    {
        const ScopedLock sl (resultLock);
        rendered     = std::make_shared<const AudioBuffer<float>> (out);
        peaks        = newPeaks;
        phrase       = newPhrase;
        renderedSr   = rate;
        renderedName = String (roundToInt (bpm)) + "bpm_" + lengthNames[lenIdx];
        renderInfo   = String (roundToInt (bpm)) + " BPM  ·  " + String (Ls / rate, 2) + " s  ·  sillaba "
                       + String (roundToInt (1000.0 * (onset.end - onset.start) / rate)) + " ms  ·  " + (srcStereo ? "voce stereo" : "voce mono");
        renderedFile = File();
    }
    renderReady.store (true);
    renderGeneration.fetch_add (1);

    // 10) Passa la copia all'anteprima senza farla ripartire da capo:
    //     se il loop sta suonando, continua dallo stesso punto (in proporzione)
    auto fresh = std::make_unique<AudioBuffer<float>> (out);
    {
        const SpinLock::ScopedLockType lock (previewLock);
        const int oldLen = previewBuf != nullptr ? previewBuf->getNumSamples() : 0;
        const int pos = previewPos.load (std::memory_order_relaxed);
        if (oldLen > 0 && pos < oldLen)
            previewPos.store ((int) ((int64) pos * Ls / oldLen), std::memory_order_relaxed);
        else if (oldLen == 0)
            previewPos.store (0, std::memory_order_relaxed);
        std::swap (previewBuf, fresh);
        ++previewGeneration;
    }
    // il buffer vecchio viene liberato qui, fuori dal lock e fuori dall'audio thread
}

juce::File VocalRiserAudioProcessor::writeRiserFile()
{
    using namespace juce;
    std::shared_ptr<const AudioBuffer<float>> buf;
    double rate;
    String name;
    {
        const ScopedLock sl (resultLock);
        if (rendered == nullptr) return {};
        if (renderedFile.existsAsFile()) return renderedFile;
        buf = rendered; rate = renderedSr; name = renderedName;
    }

    auto folder = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Chef Riser");
    if (! folder.createDirectory())
        folder = File::getSpecialLocation (File::tempDirectory);

    auto file = folder.getNonexistentChildFile ("ChefRiser_" + name + "_" + Time::getCurrentTime().formatted ("%H%M%S"),
                                                ".wav", false);

    WavAudioFormat wav;
    std::unique_ptr<OutputStream> stream (file.createOutputStream());
    if (stream == nullptr) return {};

    std::unique_ptr<AudioFormatWriter> writer (wav.createWriterFor (stream.get(), rate, 2, 24, {}, 0));
    if (writer == nullptr) return {};
    stream.release(); // ora appartiene al writer

    writer->writeFromAudioSampleBuffer (*buf, 0, buf->getNumSamples());
    writer.reset();

    {
        const ScopedLock sl (resultLock);
        if (rendered == buf) renderedFile = file;   // solo se nel frattempo non e cambiato
    }
    return file;
}

//==============================================================================
void VocalRiserAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("CAPTURE"), nullptr);

    // Salva nella sessione anche l'inizio della frase catturata ,
    // cosi riaprendo il progetto il riser c'e ancora
    {
        const juce::ScopedLock sl (captureLock);
        const int idx = publishedIdx.load();
        if (idx >= 0 && captureLens[(size_t) idx] > 0)
        {
            const int len = captureLens[(size_t) idx];
            const int chans = juce::jlimit (1, 2, captureChans[(size_t) idx]);
            // 16 bit con il suo guadagno: la sessione pesa la meta
            const float gain = juce::jmax (1.0e-6f, captures[(size_t) idx].getMagnitude (0, len));
            juce::MemoryBlock mb (sizeof (juce::int16) * (size_t) (len * chans));
            auto* w = static_cast<juce::int16*> (mb.getData());
            for (int ch = 0; ch < chans; ++ch)
            {
                const float* x = captures[(size_t) idx].getReadPointer (ch);
                for (int i = 0; i < len; ++i)
                    *w++ = (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) (juce::int16) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, x[i] / gain) * 32767.0f));
            }

            juce::ValueTree c ("CAPTURE");
            c.setProperty ("sr", sr, nullptr);
            c.setProperty ("bpm", captureBpms[(size_t) idx], nullptr);
            c.setProperty ("chans", chans, nullptr);
            c.setProperty ("len", len, nullptr);
            c.setProperty ("gain", gain, nullptr);
            c.setProperty ("syllable", syllable.load(), nullptr);
            c.setProperty ("data16", mb.toBase64Encoding(), nullptr);
            state.appendChild (c, nullptr);
        }
    }

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void VocalRiserAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);
    auto c = tree.getChildWithName ("CAPTURE");
    if (c.isValid())
    {
        juce::MemoryBlock mb;
        const int len = c["len"], chans = juce::jlimit (1, 2, (int) c["chans"]);
        const bool is16 = c.hasProperty ("data16");                     // le versioni 1.x salvavano in float ("data")
        const size_t bytes = is16 ? sizeof (juce::int16) : sizeof (float);
        if (len > 0 && len < 10 * 192000 && mb.fromBase64Encoding (c[is16 ? "data16" : "data"].toString())
             && mb.getSize() >= bytes * (size_t) len * (size_t) chans)
        {
            auto r = std::make_unique<RestoredCapture>();
            r->audio.setSize (chans, len);
            const float gain = c.getProperty ("gain", 1.0f);
            for (int ch = 0; ch < chans; ++ch)
            {
                if (! is16)
                {
                    r->audio.copyFrom (ch, 0, static_cast<const float*> (mb.getData()) + (size_t) ch * (size_t) len, len);
                    continue;
                }
                auto* x = static_cast<const juce::int16*> (mb.getData()) + (size_t) ch * (size_t) len;
                for (int i = 0; i < len; ++i)
                    r->audio.setSample (ch, i, gain * (float) (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) x[i]) / 32767.0f);
            }
            r->sr = c["sr"];
            r->bpm = c["bpm"];
            r->syllable = juce::jlimit (0, 15, (int) c.getProperty ("syllable", 0));

            const juce::ScopedLock sl (captureLock);
            restored = std::move (r);
            applyRestoredCapture();
        }
        tree.removeChild (c, nullptr);
    }

    apvts.replaceState (tree);
    paramsDirty.store (true);
}

// Chiamata con captureLock preso
void VocalRiserAudioProcessor::applyRestoredCapture()
{
    if (restored == nullptr || captureMax == 0)
        return;

    auto& src = restored->audio;
    const int slot = writeIdx ^ 1;                      // mai il buffer in cui l'audio thread sta scrivendo
    auto& dst = captures[(size_t) slot];
    const double ratio = restored->sr > 0.0 ? restored->sr / sr : 1.0;
    const int outLen = juce::jmin (captureMax, (int) (src.getNumSamples() / ratio));

    dst.clear();
    for (int ch = 0; ch < src.getNumChannels(); ++ch)
    {
        if (std::abs (ratio - 1.0) < 1.0e-6)
            dst.copyFrom (ch, 0, src, ch, 0, outLen);
        else
        {
            juce::LagrangeInterpolator interp;
            // versione che conosce la lunghezza della sorgente: non legge oltre la fine
            interp.process (ratio, src.getReadPointer (ch), dst.getWritePointer (ch), outLen, src.getNumSamples(), 0);
        }
    }
    captureLens[(size_t) slot]  = outLen;
    captureChans[(size_t) slot] = src.getNumChannels();
    captureBpms[(size_t) slot]  = restored->bpm > 0.0 ? restored->bpm : 120.0;
    publishedIdx.store (slot);
    syllable.store (restored->syllable);
    captureState.store (stateIdle);                     // la voce c'e gia: niente ascolto
    captureCounter.fetch_add (1);
    restored.reset();
}

juce::AudioProcessorEditor* VocalRiserAudioProcessor::createEditor()
{
    return new VocalRiserAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VocalRiserAudioProcessor();
}
