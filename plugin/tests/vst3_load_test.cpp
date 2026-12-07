// The built VST3 as a host sees it: it is found, instantiated, plays pink
// noise and gives back its state.
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdio>

#define CHECK(c, msg) do { if(!(c)) { std::printf("FAIL: %s\n", msg); return 1; } } while(0)

int main(int argc, char** argv)
{
  CHECK(argc > 1, "no plugin path");
  juce::ScopedJuceInitialiser_GUI gui;
  juce::VST3PluginFormat format;

  juce::OwnedArray<juce::PluginDescription> found;
  format.findAllTypesForFile(found, juce::String(argv[1]));
  CHECK(found.size() == 1, "the VST3 does not declare one plugin");
  CHECK(found[0]->isInstrument, "not declared as an instrument");

  juce::String error;
  const auto plugin = format.createInstanceFromDescription(*found[0], 48000., 512, error);
  CHECK(plugin != nullptr, error.toRawUTF8());
  CHECK(plugin->getTotalNumOutputChannels() == 2, "not a stereo output");
  plugin->prepareToPlay(48000., 512);

  juce::AudioProcessorParameter* source = nullptr;
  for(auto* p : plugin->getParameters())
    if(p->getName(64) == "Source")
      source = p;
  CHECK(source != nullptr, "no Source parameter");
  source->setValue(1.f); // the last choice: pink noise

  juce::AudioBuffer<float> audio(2, 512);
  juce::MidiBuffer midi;
  float peak = 0.f;
  for(int b = 0; b < 100; b++)
  {
    plugin->processBlock(audio, midi);
    peak = juce::jmax(peak, audio.getMagnitude(0, 512));
  }
  CHECK(peak > 0.001f && peak <= 1.f, "no sound from the VST3");

  juce::MemoryBlock state;
  plugin->getStateInformation(state);
  CHECK(state.getSize() > 0, "no state");
  plugin->setStateInformation(state.getData(), int(state.getSize()));
  plugin->releaseResources();

  std::printf("vst3: %s %s, %d parameters, peak %.3f\n", found[0]->name.toRawUTF8(), found[0]->version.toRawUTF8(),
              plugin->getParameters().size(), double(peak));
  return 0;
}
