#pragma once

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Granola
{
// Single-writer history. Each sample carries its frame number so a reader can
// distinguish overwritten audio from the frame a grain was launched against.
class LiveAudio
{
public:
  LiveAudio(int sampleRate, int channelCount, std::size_t capacity)
      : rate{sampleRate}, channels{channelCount}, m_capacity{capacity}, m_samples(capacity * channelCount)
  {
  }

  void write(uint64_t frame, int channel, float sample) noexcept
  {
    const auto tagged = (uint64_t(std::bit_cast<uint32_t>(sample)) << 32) | tag(frame);
    m_samples[(frame % m_capacity) * channels + channel].store(tagged, std::memory_order_relaxed);
  }

  void publish(uint64_t end) noexcept { m_end.store(end, std::memory_order_release); }
  uint64_t end() const noexcept { return m_end.load(std::memory_order_acquire); }
  uint64_t available(uint64_t endFrame, int seconds) const noexcept
  {
    return std::min({endFrame, uint64_t(m_capacity), uint64_t(rate) * seconds});
  }

  float sample(uint64_t frame, int channel) const noexcept
  {
    const auto tagged = m_samples[(frame % m_capacity) * channels + channel].load(std::memory_order_relaxed);
    return uint32_t(tagged) == tag(frame) ? std::bit_cast<float>(uint32_t(tagged >> 32)) : 0.f;
  }

  const int rate;
  const int channels;
  mutable std::atomic<int32_t> pins{0};

private:
  static uint32_t tag(uint64_t frame) noexcept { return uint32_t(frame) + 1; }

  const std::size_t m_capacity;
  std::vector<std::atomic<uint64_t>> m_samples;
  std::atomic<uint64_t> m_end{0};
};
}
