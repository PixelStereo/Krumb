// The plugin's processor without a DAW: it is silent without a sound, plays a
// file, a folder and a MIDI note at its sample, and finds them again from its
// state. With a path as argument, the editor is also saved there as a PNG.
#include "PluginEditor.hpp"
#include "PluginProcessor.hpp"

#include <cmath>
#include <cstdio>

using krumbplug::Processor;

#define CHECK(c, msg) do { if(!(c)) { std::printf("FAIL: %s\n", msg); return 1; } } while(0)

static void set(Processor& p, app::P id, float v)
{
  auto* parameter = p.parameters().getParameter(app::defs[id].address);
  parameter->setValueNotifyingHost(parameter->convertTo0to1(v));
}

static float get(Processor& p, app::P id)
{
  return p.parameters().getRawParameterValue(app::defs[id].address)->load();
}

//! The energy of \p blocks blocks, -1 if a sample is out of range
static double run(Processor& p, int blocks, int frames = 512)
{
  juce::AudioBuffer<float> audio(2, frames);
  juce::MidiBuffer midi;
  double energy = 0;
  for(int b = 0; b < blocks; b++)
  {
    p.processBlock(audio, midi);
    for(int c = 0; c < 2; c++)
      for(int s = 0; s < frames; s++)
      {
        const float x = audio.getSample(c, s);
        if(!std::isfinite(x) || std::abs(x) > 1.f)
          return -1;
        energy += double(x) * x;
      }
  }
  return energy;
}

static bool writeSine(const juce::File& file, double rate)
{
  juce::AudioBuffer<float> audio(1, int(rate));
  for(int i = 0; i < audio.getNumSamples(); i++)
    audio.setSample(0, i, 0.5f * std::sin(float(i) * juce::MathConstants<float>::twoPi * 220.f / float(rate)));
  file.deleteFile();
  juce::WavAudioFormat wav;
  std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
  if(!stream)
    return false;
  auto writer = wav.createWriterFor(
      stream, juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(1).withBitsPerSample(24));
  return writer && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples());
}

int main(int argc, char** argv)
{
  juce::ScopedJuceInitialiser_GUI gui;
  const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("krumb-plugin-test-" + juce::Uuid().toString());
  CHECK(folder.createDirectory(), "no temporary folder");
  struct Remove
  {
    juce::File f;
    ~Remove() { f.deleteRecursively(); }
  } remove{folder};
  const auto sine = folder.getChildFile("a.wav");
  CHECK(writeSine(sine, 44100.), "no test file");
  CHECK(writeSine(folder.getChildFile("b.wav"), 48000.), "no second test file");

  juce::MemoryBlock state;
  {
    Processor p;
    p.prepareToPlay(48000., 512);
    CHECK(run(p, 50) == 0., "sound without a sound file");

    set(p, app::Source, app::PinkNoiseSource);
    CHECK(run(p, 100) > 0.1, "no sound from pink noise");

    // As the editor opens it: read in the background, then selected
    p.open(sine);
    for(int i = 0; i < 500 && int(get(p, app::Source)) != app::FileSource; i++)
      juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
    CHECK(int(get(p, app::Source)) == app::FileSource, "opening a file does not select it");
    CHECK(p.shownSound() && p.shownSound()->rate == 48000., "the file is not at the host's rate");
    CHECK(std::abs(int(p.shownSound()->frames()) - 48000) < 4, "resampling changed the length");
    CHECK(run(p, 100) > 0.1, "no sound from a file");

    // A note starts a grain on its own sample, not at the start of the block
    set(p, app::Continuous, 0.f);
    set(p, app::DurationDev, 0.f);
    set(p, app::Reverse, 0.f);
    run(p, 600);
    CHECK(run(p, 10) < 1e-9, "sound when Continuous is off");
    {
      juce::AudioBuffer<float> audio(2, 4096);
      juce::MidiBuffer midi;
      midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 2000);
      p.processBlock(audio, midi);
      CHECK(audio.getMagnitude(0, 2000) == 0.f, "a note sounds before its sample");
      CHECK(audio.getMagnitude(2000, 2096) > 0.f, "no grain from a MIDI note");
    }
    run(p, 600);

    p.openNow(folder);
    CHECK(int(get(p, app::Source)) == app::FolderSource, "opening a folder does not select it");
    CHECK(p.folderNames().size() == 2, "the folder does not have its two sounds");
    set(p, app::Continuous, 1.f);
    CHECK(run(p, 100) > 0.1, "no sound from a folder");

    p.prepareToPlay(96000., 64);
    CHECK(p.shownSound() && p.shownSound()->rate == 96000., "no resampling after a rate change");
    CHECK(run(p, 400, 64) > 0.01, "no sound after a rate change");

    set(p, app::Density, 3.f);
    set(p, app::Gain, 0.8f);
    p.getStateInformation(state);

    if(argc > 1)
    {
      p.prepareToPlay(48000., 512);
      set(p, app::Source, app::FileSource);
      set(p, app::Continuous, 1.f);
      run(p, 20);
      std::unique_ptr<juce::AudioProcessorEditor> editor{p.createEditor()};
      const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.f);
      juce::File png{juce::String(argv[1])};
      png.deleteFile();
      juce::FileOutputStream stream(png);
      CHECK(stream.openedOk() && juce::PNGImageFormat().writeImageToStream(image, stream), "no screenshot");

      // And with every setting shown
      for(auto* child : editor->getChildren())
        if(auto* button = dynamic_cast<juce::TextButton*>(child); button && button->getButtonText() == "All settings")
          button->setToggleState(true, juce::sendNotificationSync);
      juce::File all = png.getSiblingFile(png.getFileNameWithoutExtension() + "-all.png");
      all.deleteFile();
      juce::FileOutputStream allStream(all);
      CHECK(allStream.openedOk()
                && juce::PNGImageFormat().writeImageToStream(
                    editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.f), allStream),
            "no screenshot of all settings");
    }
  }

  Processor q;
  q.prepareToPlay(48000., 512);
  q.setStateInformation(state.getData(), int(state.getSize()));
  CHECK(std::abs(get(q, app::Density) - 3.f) < 1e-3f, "Density not restored");
  CHECK(std::abs(get(q, app::Gain) - 0.8f) < 1e-3f, "Gain not restored");
  CHECK(int(get(q, app::Source)) == app::FolderSource, "Source not restored");
  CHECK(q.folderNames().size() == 2, "the folder is not restored");
  CHECK(run(q, 100) > 0.1, "no sound from a restored state");

  // A missing sound keeps its path in the session
  CHECK(sine.deleteFile(), "cannot delete the test file");
  Processor r;
  r.setStateInformation(state.getData(), int(state.getSize()));
  juce::MemoryBlock again;
  r.getStateInformation(again);
  const std::string_view saved{static_cast<const char*>(again.getData()), again.getSize()};
  CHECK(saved.find("a.wav") != std::string_view::npos, "the path of a missing file is lost");

  std::printf("plugin: all checks passed\n");
  return 0;
}
