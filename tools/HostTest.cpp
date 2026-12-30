// Development tool: loads the built VST3 through JUCE's VST3 hosting code and
// exercises it the way a DAW does (bus layouts, sample rates, odd block sizes,
// automation, state recall, programs, editor creation, latency alignment).
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdio>

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("[%s] %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}

static bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::printf ("usage: V76HostTest <plugin.vst3>\n"); return 2; }

    juce::AudioPluginFormatManager fm;
    fm.addFormat (new juce::VST3PluginFormat());
    juce::OwnedArray<juce::PluginDescription> types;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (types, juce::String (argv[1]));
    check (types.size() == 1, "VST3 scanned: " + juce::String (types.size()) + " plug-in type(s)");
    if (types.isEmpty()) return 1;
    const auto desc = *types[0];
    std::printf ("      name '%s', manufacturer '%s', category '%s', version %s\n", desc.name.toRawUTF8(), desc.manufacturerName.toRawUTF8(),
                 desc.category.toRawUTF8(), desc.version.toRawUTF8());

    juce::String err;
    auto plugin = fm.createPluginInstance (desc, 48000.0, 512, err);
    check (plugin != nullptr, "instantiate " + err);
    if (plugin == nullptr) return 1;

    const auto params = plugin->getParameters();
    check (params.size() >= 28, "parameters exposed: " + juce::String (params.size()));
    check (plugin->getNumPrograms() >= 18, "factory programs: " + juce::String (plugin->getNumPrograms()));

    // ---- bus layouts
    {
        auto stereo = plugin->getBusesLayout();
        stereo.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        stereo.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        check (plugin->checkBusesLayoutSupported (stereo), "stereo layout supported");
        auto mono = stereo;
        mono.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
        mono.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        check (plugin->checkBusesLayoutSupported (mono), "mono layout supported");
    }

    juce::MidiBuffer midi;
    juce::Random rnd (1234);

    // ---- sample rates x block sizes, with random automation
    bool finite = true;
    float maxAbs = 0.0f;
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        plugin->releaseResources();
        plugin->setPlayConfigDetails (2, 2, sr, 4096);
        plugin->prepareToPlay (sr, 4096);
        for (int bs : { 1, 7, 64, 333, 512, 4096 })
        {
            juce::AudioBuffer<float> buf (2, bs);
            for (int rep = 0; rep < (bs < 64 ? 400 : 30); ++rep)
            {
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < bs; ++i) buf.setSample (c, i, 0.5f * (rnd.nextFloat() * 2.0f - 1.0f));
                if (rep % 5 == 0)
                {
                    auto* p = params[rnd.nextInt (params.size())];
                    const auto n = p->getName (64);
                    if (! n.containsIgnoreCase ("oversampling") && n != "Bypass" && ! n.containsIgnoreCase ("program")) p->setValueNotifyingHost (rnd.nextFloat());
                }
                plugin->processBlock (buf, midi);
                finite = finite && allFinite (buf);
                maxAbs = juce::jmax (maxAbs, buf.getMagnitude (0, bs));
            }
        }
    }
    check (finite, "all sample rates (44.1-192 kHz) x block sizes (1..4096) with random automation: output finite (max " + juce::String (maxAbs, 2) + ")");

    // ---- state recall
    {
        auto isOwn = [] (juce::AudioProcessorParameter* p) {
            const auto n = p->getName (64);
            return n != "Bypass" && ! n.containsIgnoreCase ("program");
        };
        for (auto* p : params) if (isOwn (p)) p->setValueNotifyingHost (rnd.nextFloat());
        juce::MemoryBlock state;
        plugin->getStateInformation (state);
        std::vector<float> saved;
        for (auto* p : params) saved.push_back (p->getValue());
        for (auto* p : params) if (isOwn (p)) p->setValueNotifyingHost (rnd.nextFloat());
        plugin->setStateInformation (state.getData(), (int) state.getSize());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300); // let parameter notifications settle
        double worst = 0.0;
        for (size_t i = 0; i < saved.size(); ++i)
        {
            if (! isOwn (params[(int) i])) continue;
            const double e = std::abs (params[(int) i]->getValue() - saved[i]);
            if (e > 1.0e-4) std::printf ("      mismatch: %s\n", params[(int) i]->getName (64).toRawUTF8());
            worst = juce::jmax (worst, e);
        }
        std::printf ("      host-side parameter cache after setState: max diff %.6f (VST3 hosts refresh it asynchronously)\n", worst);
        // plug-in side truth: the state written after the restore must equal the state that was restored
        juce::MemoryBlock again;
        plugin->getStateInformation (again);
        auto stripVersion = [] (const juce::MemoryBlock& mb) {
            auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
            return xml != nullptr ? xml->toString() : juce::String();
        };
        const auto a = stripVersion (state), b = stripVersion (again);
        check (a.isNotEmpty() && a == b, "state save -> restore -> save is identical (" + juce::String ((int) state.getSize()) + " bytes)");
    }

    // ---- programs
    {
        bool ok = true;
        plugin->prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> buf (2, 512);
        for (int prog = 0; prog < plugin->getNumPrograms(); ++prog)
        {
            plugin->setCurrentProgram (prog);
            for (int rep = 0; rep < 20; ++rep)
            {
                for (int i = 0; i < 512; ++i) buf.setSample (0, i, 0.3f * std::sin ((float) (rep * 512 + i) * 0.05f)), buf.setSample (1, i, buf.getSample (0, i));
                plugin->processBlock (buf, midi);
                ok = ok && allFinite (buf);
            }
            std::printf ("      program %2d %-26s out peak %.3f\n", prog, plugin->getProgramName (prog).toRawUTF8(), buf.getMagnitude (0, 512));
        }
        check (ok, "all factory programs load and process");
    }

    // ---- latency report + phase-exact dry path through the VST3 wrapper
    {
        // reset to defaults via program 0, then mix = 0 %
        plugin->setCurrentProgram (0);
        juce::AudioProcessorParameter* mix = nullptr;
        for (auto* p : params) if (p->getName (64) == "Mix") mix = p;
        check (mix != nullptr, "Mix parameter found");
        if (mix != nullptr) mix->setValueNotifyingHost (0.0f);
        plugin->prepareToPlay (48000.0, 256);
        juce::AudioBuffer<float> warm (2, 256);
        warm.clear();
        for (int i = 0; i < 8; ++i) plugin->processBlock (warm, midi);
        const int lat = plugin->getLatencySamples();
        check (lat > 0, "latency reported to host: " + juce::String (lat) + " samples (4x oversampling)");
        std::vector<float> in (48128), out (48128);
        for (auto& v : in) v = 0.4f * (rnd.nextFloat() * 2.0f - 1.0f);
        for (int off = 0; off + 256 <= 48128; off += 256)
        {
            juce::AudioBuffer<float> b (2, 256);
            for (int i = 0; i < 256; ++i) { b.setSample (0, i, in[(size_t) (off + i)]); b.setSample (1, i, in[(size_t) (off + i)]); }
            plugin->processBlock (b, midi);
            for (int i = 0; i < 256; ++i) out[(size_t) (off + i)] = b.getSample (0, i);
        }
        double err = 0.0;
        for (int i = lat + 2000; i < 48000; ++i) err = juce::jmax (err, (double) std::abs (out[(size_t) i] - in[(size_t) (i - lat)]));
        check (err < 1.0e-6, "dry path aligned to reported latency (max error " + juce::String (err, 9) + ")");
        if (mix != nullptr) mix->setValueNotifyingHost (1.0f);
    }

    // ---- host bypass keeps the latency (no time shift when the DAW bypasses the plug-in)
    if (auto* bp = plugin->getBypassParameter())
    {
        plugin->setCurrentProgram (1);
        plugin->prepareToPlay (48000.0, 256);
        bp->setValueNotifyingHost (1.0f);
        const int lat = plugin->getLatencySamples();
        std::vector<float> in (24064), out (24064);
        for (auto& v : in) v = 0.4f * (rnd.nextFloat() * 2.0f - 1.0f);
        for (int off = 0; off + 256 <= (int) in.size(); off += 256)
        {
            juce::AudioBuffer<float> b (2, 256);
            for (int i = 0; i < 256; ++i) { b.setSample (0, i, in[(size_t) (off + i)]); b.setSample (1, i, in[(size_t) (off + i)]); }
            plugin->processBlock (b, midi);
            for (int i = 0; i < 256; ++i) out[(size_t) (off + i)] = b.getSample (0, i);
        }
        double err = 0.0;
        for (int i = lat + 4000; i < (int) in.size(); ++i) err = juce::jmax (err, (double) std::abs (out[(size_t) i] - in[(size_t) (i - lat)]));
        check (err < 1.0e-6, "host bypass is latency-compensated (max error " + juce::String (err, 9) + ")");
        bp->setValueNotifyingHost (0.0f);
    }

    // ---- double precision
    if (plugin->supportsDoublePrecisionProcessing())
    {
        plugin->releaseResources();
        plugin->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
        plugin->prepareToPlay (48000.0, 512);
        juce::AudioBuffer<double> b (2, 512);
        bool ok = true;
        for (int rep = 0; rep < 50; ++rep)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, 0.3 * std::sin ((rep * 512 + i) * 0.03));
            plugin->processBlock (b, midi);
            for (int i = 0; i < 512; ++i) ok = ok && std::isfinite (b.getSample (0, i));
        }
        check (ok, "64-bit (double precision) processing");
        plugin->releaseResources();
        plugin->setProcessingPrecision (juce::AudioProcessor::singlePrecision);
    }

    // ---- editor
    {
        plugin->prepareToPlay (48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (plugin->createEditorIfNeeded());
        check (ed != nullptr, "editor created (" + (ed ? juce::String (ed->getWidth()) + "x" + juce::String (ed->getHeight()) : juce::String()) + ")");
        if (ed != nullptr)
        {
            ed->setSize (ed->getWidth() * 3 / 2, ed->getHeight() * 3 / 2);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            plugin->editorBeingDeleted (ed.get());
            ed = nullptr;
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    }

    plugin->releaseResources();
    plugin = nullptr;
    std::printf ("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
