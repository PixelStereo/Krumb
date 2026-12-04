#include "effects.hpp"

#include "faust/dsp/dsp.h"
#include "faust/gui/UI.h"
#include "faust/gui/meta.h"
#include "generated/NyxFxBandPass.h"
#include "generated/NyxFxChorus.h"
#include "generated/NyxFxCompressor.h"
#include "generated/NyxFxDelay.h"
#include "generated/NyxFxDistortion.h"
#include "generated/NyxFxEqualizer.h"
#include "generated/NyxFxFlanger.h"
#include "generated/NyxFxHighPass.h"
#include "generated/NyxFxLowPass.h"
#include "generated/NyxFxNoiseGate.h"
#include "generated/NyxFxReverb.h"
#include "generated/NyxFxStereoWidth.h"
#include "generated/NyxFxTremolo.h"

#include <algorithm>
#include <cmath>

namespace app::fx
{
const std::array<Model, 13> models{{
    {"lowpass", "Low-pass filter", 1.f},
    {"highpass", "High-pass filter", 1.f},
    {"bandpass", "Band-pass filter", 1.f},
    {"eq", "3-band EQ", 1.f},
    {"delay", "Delay", .35f},
    {"reverb", "Freeverb", .35f},
    {"distortion", "Distortion", 1.f},
    {"compressor", "Compressor", 1.f},
    {"gate", "Noise gate", 1.f},
    {"chorus", "Chorus", .5f},
    {"flanger", "Flanger", .5f},
    {"tremolo", "Tremolo", 1.f},
    {"width", "Stereo width", 1.f},
}};

namespace
{
template <typename Dsp>
std::unique_ptr<dsp> makeProcessor()
{
  return std::make_unique<Dsp>();
}

constexpr std::array factories{
    &makeProcessor<NyxFxLowPass>, &makeProcessor<NyxFxHighPass>, &makeProcessor<NyxFxBandPass>,
    &makeProcessor<NyxFxEqualizer>, &makeProcessor<NyxFxDelay>, &makeProcessor<NyxFxReverb>,
    &makeProcessor<NyxFxDistortion>, &makeProcessor<NyxFxCompressor>, &makeProcessor<NyxFxNoiseGate>,
    &makeProcessor<NyxFxChorus>, &makeProcessor<NyxFxFlanger>, &makeProcessor<NyxFxTremolo>,
    &makeProcessor<NyxFxStereoWidth>,
};

float finiteSample(float sample)
{
  return std::isfinite(sample) ? sample : 0.f;
}
}

struct Effect::Backend final : UI
{
  explicit Backend(Effect& owner) : effect(owner) {}
  Effect& effect;
  std::unique_ptr<dsp> processor;
  std::array<float*, 128> zones{};

  void add(const char* label, float* zone, float initial, float low, float high, float step)
  {
    const auto index = effect.m_controls.size();
    if(index >= zones.size())
      return;
    effect.m_controls.push_back({label, low, high, initial, step});
    effect.m_values[index].store(initial, std::memory_order_relaxed);
    zones[index] = zone;
  }
  void openTabBox(const char*) override {}
  void openHorizontalBox(const char*) override {}
  void openVerticalBox(const char*) override {}
  void closeBox() override {}
  void addButton(const char* l, float* z) override { add(l, z, 0, 0, 1, 1); }
  void addCheckButton(const char* l, float* z) override { add(l, z, 0, 0, 1, 1); }
  void addVerticalSlider(const char* l, float* z, float v, float lo, float hi, float step) override
  {
    add(l, z, v, lo, hi, step);
  }
  void addHorizontalSlider(const char* l, float* z, float v, float lo, float hi, float step) override
  {
    add(l, z, v, lo, hi, step);
  }
  void addNumEntry(const char* l, float* z, float v, float lo, float hi, float step) override
  {
    add(l, z, v, lo, hi, step);
  }
  void addHorizontalBargraph(const char*, float*, float, float) override {}
  void addVerticalBargraph(const char*, float*, float, float) override {}
  void addSoundfile(const char*, const char*, Soundfile**) override {}
};

Effect::Effect(const Model& model)
    : m_model(model), m_backend(std::make_unique<Backend>(*this)), m_wet(model.wet)
{
}

Effect::~Effect() = default;

std::shared_ptr<Effect> Effect::create(std::string_view key, int sampleRate)
{
  const auto model = std::find_if(models.begin(), models.end(), [key](const auto& m) { return m.key == key; });
  if(model == models.end())
    return {};
  auto effect = std::shared_ptr<Effect>(new Effect(*model));
  effect->m_backend->processor = factories[std::size_t(model - models.begin())]();
  effect->prepare(sampleRate);
  effect->m_backend->processor->buildUserInterface(effect->m_backend.get());
  return effect;
}

void Effect::prepare(int sampleRate)
{
  const int rate = std::clamp(sampleRate, 8000, 192000);
  m_backend->processor->init(rate);
  m_smooth = 1.f - std::exp(-1.f / (.008f * rate));
  m_blend = enabled() ? wet() : 0.f;
}

float Effect::value(std::size_t index) const
{
  return m_values[index].load(std::memory_order_relaxed);
}

void Effect::setValue(std::size_t index, float amount)
{
  if(index < m_controls.size() && std::isfinite(amount))
  {
    const auto& c = m_controls[index];
    m_values[index].store(std::clamp(amount, c.minimum, c.maximum), std::memory_order_relaxed);
  }
}

void Effect::setWet(float wet)
{
  if(std::isfinite(wet))
    m_wet.store(std::clamp(wet, 0.f, 1.f), std::memory_order_relaxed);
}

void Effect::process(float* audio, int frames, int channels, bool chainEnabled) noexcept
{
  for(std::size_t i = 0; i < m_controls.size(); ++i)
    *m_backend->zones[i] = value(i);

  constexpr int block = 64;
  float left[block], right[block], outLeft[block], outRight[block];
  float* input[] = {left, right};
  float* output[] = {outLeft, outRight};
  const float goal = chainEnabled && enabled() ? wet() : 0.f;
  for(int offset = 0; offset < frames; offset += block)
  {
    const int count = std::min(frames - offset, block);
    for(int i = 0; i < count; ++i)
    {
      const auto* frame = audio + (offset + i) * channels;
      left[i] = finiteSample(frame[0]);
      right[i] = channels > 1 ? finiteSample(frame[1]) : left[i];
    }
    m_backend->processor->compute(count, input, output);
    for(int i = 0; i < count; ++i)
    {
      m_blend += (goal - m_blend) * m_smooth;
      auto* frame = audio + (offset + i) * channels;
      const float l = std::clamp(left[i] + m_blend * (finiteSample(outLeft[i]) - left[i]), -16.f, 16.f);
      const float r = std::clamp(right[i] + m_blend * (finiteSample(outRight[i]) - right[i]), -16.f, 16.f);
      if(channels > 1)
      {
        frame[0] = l;
        frame[1] = r;
      }
      else
        frame[0] = 0.5f * (l + r);
    }
  }
}

void Chain::replace(List effects)
{
  auto replacement = std::make_unique<const List>(std::move(effects));
  {
    std::lock_guard lock(m_lock);
    m_pending.swap(replacement);
    m_dirty.store(true, std::memory_order_release);
  }
}

void Chain::prepare(int sampleRate)
{
  std::lock_guard lock(m_lock);
  if(m_dirty.exchange(false, std::memory_order_relaxed))
    m_current.swap(m_pending);
  if(m_current)
    for(const auto& effect : *m_current)
      effect->prepare(sampleRate);
}

void Chain::process(float* audio, int frames, int channels) noexcept
{
  if(m_dirty.load(std::memory_order_acquire))
    if(std::unique_lock lock(m_lock, std::try_to_lock); lock)
    {
      // The retired list stays in m_pending until the next edit, which frees it off the audio thread.
      m_current.swap(m_pending);
      m_dirty.store(false, std::memory_order_relaxed);
    }
  if(m_current)
  {
    const bool enabled = m_enabled.load(std::memory_order_relaxed);
    for(const auto& effect : *m_current)
      effect->process(audio, frames, channels, enabled);
  }
}
}
