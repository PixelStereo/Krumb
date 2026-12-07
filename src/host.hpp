#pragma once
// Granola's processor (as it is in score) with what a host gives it: its
// controls as atomics, the sounds, MIDI, a clock and the output buffers.
#include "params.hpp"
// The plugin is built without the output effects: the DAW has its own
#ifndef KRUMB_NO_EFFECTS
#include <pxs/faust/Effects.h>
#endif

#include <GranolaModel.hpp>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace app
{
//! A sound, in as many channels as its file has
struct Sound
{
  std::string name, path;
  double rate{48000};
  std::vector<std::vector<float>> data;
  std::vector<const float*> ptrs;
  std::atomic<int32_t> pins{0};
  std::atomic<bool> requested{false};

  int channels() const { return int(data.size()); }
  std::size_t frames() const { return data.empty() ? 0 : data[0].size(); }
  double seconds() const { return rate > 0 ? double(frames()) / rate : 0.; }
  void finish()
  {
    ptrs.clear();
    for(auto& c : data)
      ptrs.push_back(c.data());
  }
};

std::shared_ptr<Sound> makePinkNoise(int rate);

//! What the processor plays: one file, and a folder of them
struct Library
{
  std::shared_ptr<Sound> file;
  std::shared_ptr<Sound> pinkNoise, capture;
  std::shared_ptr<Granola::LiveAudio> live;
  std::shared_ptr<Sound> singleSound(int source) const;
  std::string folderPath;
  std::vector<std::shared_ptr<Sound>> folder;
  std::vector<std::string> names;
  std::vector<halp::sound_view> views;
  uint64_t generation{1};

  void finish();
  bool pinned() const;
};

class Host
{
public:
  static constexpr int block = 512;
  static constexpr int heads = 32;
  static constexpr int meteredOutputs = 64;

  Host();
  ~Host();

  // ---- the interface's thread
  void set(P id, double v) noexcept { m_values[id].store(float(v), std::memory_order_relaxed); }
  double get(P id) const noexcept { return m_values[id].load(std::memory_order_relaxed); }
  void trigger() noexcept { m_trigger.store(true, std::memory_order_relaxed); }
  void midi(uint8_t status, uint8_t d1, uint8_t d2); // any thread
  bool configure(double rate, int outputCapacity = 0, int deviceChannels = 2); // audio stopped
  double rate() const { return m_rate; }
  void setLibrary(std::shared_ptr<Library> lib);
  void setLiveSeconds(int seconds) { m_live_seconds.store(seconds, std::memory_order_relaxed); }
  void collect(); // frees what the audio thread let go of, once no grain pins it
  int deviceChannels() const { return m_device_channels; }
#ifndef KRUMB_NO_EFFECTS
  pxs::faust::Chain& effects() { return m_effects; }
#endif

  // ---- what the panel shows
  int headCount() const noexcept { return m_head_count.load(std::memory_order_relaxed); }
  double headPos(int i) const noexcept { return m_head_pos[i].load(std::memory_order_relaxed) / 65535.; }
  double headAmp(int i) const noexcept { return m_head_amp[i].load(std::memory_order_relaxed) / 255.; }
  struct HeadMotion
  {
    uint32_t id{};
    Granola::Grain::ReadPath path;
    uint64_t firstFrame{};
    double progress{}, seconds{};
  };
  struct HeadMotionFrame
  {
    std::array<HeadMotion, heads> grains{};
    int count{};
  };
  HeadMotionFrame headMotions() const;
  Granola::Granola::OutputRoute outputRoute() const;
  bool scanning() const noexcept { return m_scanning.load(std::memory_order_relaxed); }
  double scanAt() const noexcept { return m_scan.load(std::memory_order_relaxed) / 65535.; }
  int currentFile() const noexcept { return m_current.load(std::memory_order_relaxed); } // in the folder, -1: the file
  int outputs() const noexcept { return m_outputs.load(std::memory_order_relaxed); }
  //! The loudest sample the output made since the last call, before it was clipped
  float takePeak() noexcept { return m_peak.exchange(0.f, std::memory_order_relaxed); }

  float takeOutputPeak(int channel) noexcept { return m_output_peaks[channel].exchange(0.f, std::memory_order_relaxed); }

  // ---- the audio thread
  void midiRealtime(uint8_t status, uint8_t d1, uint8_t d2) noexcept;
  void render(float* out, int frames, int channels) noexcept;

private:
  void applySound(int source) noexcept;
  void applyParams() noexcept;
  void takeLibrary() noexcept;
  void reserveOutputs(int n);
  void setOutputs(int n);

  std::array<std::atomic<float>, Count> m_values;
  std::atomic<int> m_live_seconds{10};
  std::atomic<bool> m_trigger{false};
  double m_rate{48000};
  std::unique_ptr<Granola::Granola> g;
#ifndef KRUMB_NO_EFFECTS
  pxs::faust::Chain m_effects;
#endif
  int m_device_channels{2};
  int64_t m_frames_run{0};

  std::vector<std::vector<double>> m_out;
  std::vector<double*> m_out_ptrs;
  std::atomic<int> m_outputs{2};

  std::mutex m_lock;
  std::shared_ptr<Library> m_pending;
  std::vector<std::shared_ptr<Library>> m_trash;
  std::atomic<bool> m_has_pending{false};
  std::atomic<float> m_peak{0.f};
  std::array<std::atomic<float>, meteredOutputs> m_output_peaks{};
  std::shared_ptr<Library> m_lib;

  std::vector<std::array<uint8_t, 3>> m_midi_in, m_midi_now, m_midi_rt;
  std::mutex m_midi_lock;

  std::array<float, Count> m_applied;
  std::array<std::atomic<uint16_t>, heads> m_head_pos{}, m_head_amp{};
  mutable std::mutex m_visual_lock;
  HeadMotionFrame m_visual_frame;
  Granola::Granola::OutputRoute m_output_route;
  std::atomic<int> m_head_count{0}, m_current{-1};
  std::atomic<bool> m_scanning{false};
  std::atomic<uint16_t> m_scan{0};
  bool m_playing_known{false};
};
}
