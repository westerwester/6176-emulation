// Development tool: renders the plug-in editor to a PNG (used to check the GUI
// without a host). Feeds a test signal so that the meters show activity.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("v76_snapshot.png"));
    const float scale = argc > 2 ? juce::String (argv[2]).getFloatValue() : 1.0f;
    const int preset = argc > 3 ? juce::String (argv[3]).getIntValue() : 1;

    auto proc = std::make_unique<V76AudioProcessor>();
    proc->setPlayConfigDetails (2, 2, 48000.0, 512);
    proc->prepareToPlay (48000.0, 512);
    proc->setCurrentProgram (preset);

    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
    editor->setSize (juce::roundToInt (1180 * scale), juce::roundToInt (600 * scale));
    editor->setVisible (true);

    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    double ph = 0.0;
    for (int frame = 0; frame < 45; ++frame)
    {
        for (int b = 0; b < 4; ++b)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float env = 0.6f + 0.4f * (float) std::sin (ph * 0.0007);
                const float s = 0.25f * env * (float) (std::sin (ph * 2.0 * juce::MathConstants<double>::pi * 220.0 / 48000.0)
                                                      + 0.35 * std::sin (ph * 2.0 * juce::MathConstants<double>::pi * 1310.0 / 48000.0));
                buf.setSample (0, i, s);
                buf.setSample (1, i, s * 0.9f);
                ph += 1.0;
            }
            proc->processBlock (buf, midi);
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (34);
    }

    auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat png;
    const bool ok = os.openedOk() && png.writeImageToStream (img, os);
    editor = nullptr;
    proc = nullptr;
    std::printf ("%s %s (%dx%d)\n", ok ? "wrote" : "FAILED", out.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    return ok ? 0 : 1;
}
