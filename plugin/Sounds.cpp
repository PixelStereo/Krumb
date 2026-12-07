#include "Sounds.hpp"

#include <algorithm>
#include <cmath>

namespace krumbplug
{
namespace
{
constexpr int maxChannels = 64;
constexpr juce::int64 maxFrames = juce::int64(1) << 28; // more than 90 minutes at 48 kHz

std::unique_ptr<juce::AudioFormatManager> formats()
{
  auto manager = std::make_unique<juce::AudioFormatManager>();
  manager->registerBasicFormats();
  return manager;
}
}

bool isSound(const juce::File& file)
{
  const auto manager = formats();
  return manager->findFormatForFileExtension(file.getFileExtension()) != nullptr;
}

std::shared_ptr<app::Sound> readSound(const juce::File& file)
{
  const auto manager = formats();
  const std::unique_ptr<juce::AudioFormatReader> reader{manager->createReaderFor(file)};
  if(!reader || reader->lengthInSamples < 8 || reader->lengthInSamples > maxFrames
     || reader->numChannels < 1 || reader->sampleRate <= 0)
    return {};

  const int channels = std::min(int(reader->numChannels), maxChannels);
  const int frames = int(reader->lengthInSamples);

  auto sound = std::make_shared<app::Sound>();
  sound->name = file.getFileName().toStdString();
  sound->path = file.getFullPathName().toStdString();
  sound->rate = reader->sampleRate;
  sound->data.assign(std::size_t(channels), std::vector<float>(std::size_t(frames)));

  std::vector<float*> into;
  for(auto& c : sound->data)
    into.push_back(c.data());
  if(!reader->read(into.data(), channels, 0, frames))
    return {};
  for(auto& c : sound->data)
    for(auto& x : c)
      x = std::isfinite(x) ? x : 0.f;
  sound->finish();
  return sound;
}

juce::Array<juce::File> soundsIn(const juce::File& folder)
{
  auto files = folder.findChildFiles(juce::File::findFiles, false);
  files.removeIf([](const juce::File& f) { return f.isHidden() || !isSound(f); });
  std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b) {
    return a.getFileName().compareNatural(b.getFileName()) < 0;
  });
  return files;
}

std::shared_ptr<app::Sound> atRate(const std::shared_ptr<app::Sound>& sound, double rate)
{
  if(!sound || rate <= 0 || sound->rate == rate)
    return sound;

  auto result = std::make_shared<app::Sound>();
  result->name = sound->name;
  result->path = sound->path;
  result->rate = rate;
  const double step = sound->rate / rate;
  for(const auto& src : sound->data)
  {
    auto& dst = result->data.emplace_back(std::max<std::size_t>(8, std::size_t(double(src.size()) / step)));
    for(std::size_t i = 0; i < dst.size(); ++i)
    {
      const double x = double(i) * step;
      const auto a = std::min(std::size_t(x), src.size() - 1);
      const auto b = std::min(a + 1, src.size() - 1);
      dst[i] = src[a] + float(x - double(a)) * (src[b] - src[a]);
    }
  }
  result->finish();
  return result;
}
}
