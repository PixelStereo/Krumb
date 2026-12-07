#pragma once
// KRUMB in a DAW: the engine of the app (app::Host), its controls as the
// host's parameters, the DAW's MIDI and tempo, and the sounds in its state.
#include "host.hpp"

#include <juce_audio_utils/juce_audio_utils.h>

#include <array>
#include <atomic>
#include <mutex>

namespace krumbplug
{
//! Whether a control of the app is a parameter of the plugin. The DAW gives the
//! tempo, and the output is the plugin's stereo bus.
constexpr bool isParameter(app::P id) noexcept
{
  return id != app::Tempo && id != app::OutChannels;
}

class Processor final
    : public juce::AudioProcessor
    , public juce::ChangeBroadcaster // the sounds changed
    , private juce::Timer
    , private juce::AsyncUpdater
{
public:
  Processor();
  ~Processor() override;

  void prepareToPlay(double rate, int blockSize) override;
  void releaseResources() override { }
  bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override;
  using juce::AudioProcessor::processBlock;

  juce::AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override { return true; }

  const juce::String getName() const override { return "Krumb"; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 0.; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override { }
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override { }
  void getStateInformation(juce::MemoryBlock& data) override;
  void setStateInformation(const void* data, int size) override;

  // ---- the editor
  juce::AudioProcessorValueTreeState& parameters() { return m_parameters; }
  app::Host& host() { return m_host; }

  //! Reads a file or a folder in the background, then plays it
  void open(const juce::File& fileOrFolder);
  //! The same, done when it returns
  void openNow(const juce::File& fileOrFolder);
  bool loading() const { return m_loading.load() > 0; }

  std::shared_ptr<app::Sound> shownSound() const; // what the waveform draws
  juce::StringArray folderNames() const;
  juce::String status() const;

private:
  void timerCallback() override { m_host.collect(); }
  void handleAsyncUpdate() override; // the source follows what open() read

  //! Reads and plays it, unless a later request of the same kind came; true if it plays
  bool load(const juce::File& path, bool folder, uint64_t request);
  void publish(); // with m_lock held
  void select(app::SoundSource source);

  juce::AudioProcessorValueTreeState m_parameters;
  std::array<std::atomic<float>*, app::Count> m_values{};
  app::Host m_host;

  mutable std::mutex m_lock; // what follows
  double m_rate{48000};
  juce::String m_filePath, m_folderPath, m_error;
  std::shared_ptr<app::Sound> m_file, m_pink; // m_file as decoded
  std::shared_ptr<app::Sound> m_resampled;    // the one in m_library->file was made from this
  std::vector<std::shared_ptr<app::Sound>> m_folder;
  std::shared_ptr<app::Library> m_library;
  uint64_t m_generation{1};

  std::atomic<uint64_t> m_fileRequest{0}, m_folderRequest{0};
  std::atomic<int> m_loading{0}, m_toSelect{-1};
  std::atomic<bool> m_closing{false};
  juce::ThreadPool m_pool{1}; // last: its jobs use all of the above
};
}
