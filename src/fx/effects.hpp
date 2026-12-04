#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string_view>
#include <vector>

namespace app::fx
{
struct Model
{
  std::string_view key, name;
  float wet;
};

struct Control
{
  std::string_view name;
  float minimum, maximum, initial, step;
};

extern const std::array<Model, 13> models;

class Effect
{
public:
  ~Effect();
  static std::shared_ptr<Effect> create(std::string_view key, int sampleRate);

  const Model& model() const { return m_model; }
  const std::vector<Control>& controls() const { return m_controls; }
  float value(std::size_t index) const;
  void setValue(std::size_t index, float value);
  float wet() const { return m_wet.load(std::memory_order_relaxed); }
  void setWet(float wet);
  bool enabled() const { return m_enabled.load(std::memory_order_relaxed); }
  void setEnabled(bool enabled) { m_enabled.store(enabled, std::memory_order_relaxed); }

private:
  friend class Chain;
  explicit Effect(const Model& model);
  void prepare(int sampleRate);
  void process(float* audio, int frames, int channels, bool enabled) noexcept;

  struct Backend;
  const Model& m_model;
  std::unique_ptr<Backend> m_backend;
  std::vector<Control> m_controls;
  std::array<std::atomic<float>, 128> m_values{};
  std::atomic<float> m_wet;
  std::atomic<bool> m_enabled{true};
  float m_blend{};
  float m_smooth{};
};

class Chain
{
public:
  using List = std::vector<std::shared_ptr<Effect>>;
  static constexpr std::size_t maxEffects = 16;

  void replace(List effects);
  void setEnabled(bool enabled) { m_enabled.store(enabled, std::memory_order_relaxed); }
  void prepare(int sampleRate); // audio stopped
  void process(float* audio, int frames, int channels) noexcept;

private:
  std::mutex m_lock;
  std::unique_ptr<const List> m_pending, m_current;
  std::atomic<bool> m_dirty{false};
  std::atomic<bool> m_enabled{true};
};
}
