#include "PluginProcessor.hpp"

#include "PluginEditor.hpp"
#include "Sounds.hpp"

#include <algorithm>
#include <cmath>

namespace krumbplug
{
namespace
{
constexpr const char* filePathKey = "filePath";
constexpr const char* folderPathKey = "folderPath";

//! The address of a control is the identity of its parameter: sessions and automation rest on it
std::unique_ptr<juce::RangedAudioParameter> parameter(const app::Def& d)
{
  const juce::ParameterID id{d.address, 1};
  const juce::String name = juce::CharPointer_UTF8(d.label);
  switch(d.kind)
  {
    case app::Kind::Bool:
      return std::make_unique<juce::AudioParameterBool>(id, name, d.def > 0.5);
    case app::Kind::Int:
      return std::make_unique<juce::AudioParameterInt>(id, name, int(d.min), int(d.max), int(d.def));
    case app::Kind::Choice: {
      auto labels = juce::StringArray::fromTokens(juce::String(juce::CharPointer_UTF8(d.labels)), ",", "");
      // Capture and Live input need the app's audio input
      if(d.id == app::Source)
        labels.removeRange(app::CaptureSource, labels.size());
      return std::make_unique<juce::AudioParameterChoice>(id, name, labels, int(d.def));
    }
    case app::Kind::Float:
      break;
  }
  const auto min = float(d.min), max = float(d.max);
  const auto skew = float(d.skew);
  juce::NormalisableRange<float> range{
      min, max,
      [skew](float lo, float hi, float n) { return lo + (hi - lo) * std::pow(juce::jlimit(0.f, 1.f, n), skew); },
      [skew](float lo, float hi, float v) {
        return std::pow(juce::jlimit(0.f, 1.f, (v - lo) / (hi - lo)), 1.f / skew);
      }};
  const int decimals = d.decimals;
  const juce::String unit = juce::CharPointer_UTF8(app::unitOf(d.id));
  return std::make_unique<juce::AudioParameterFloat>(
      id, name, range, float(d.def),
      juce::AudioParameterFloatAttributes{}
          .withStringFromValueFunction([decimals, unit](float v, int) { return juce::String(v, decimals) + unit; })
          .withValueFromStringFunction([](const juce::String& s) { return s.getFloatValue(); }));
}

juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
  juce::AudioProcessorValueTreeState::ParameterLayout result;
  for(const auto& d : app::defs)
    if(isParameter(d.id))
      result.add(parameter(d));
  return result;
}
}

Processor::Processor()
    : juce::AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
    , m_parameters(*this, nullptr, "krumb", layout())
{
  for(const auto& d : app::defs)
    if(isParameter(d.id))
      m_values[d.id] = m_parameters.getRawParameterValue(d.address);
  {
    std::lock_guard lock{m_lock};
    publish();
  }
  startTimer(500);
}

Processor::~Processor()
{
  stopTimer();
  m_closing = true;
  m_pool.removeAllJobs(true, -1);
  cancelPendingUpdate();
}

void Processor::handleAsyncUpdate()
{
  if(const int source = m_toSelect.exchange(-1); source >= 0)
    select(app::SoundSource(source));
}

bool Processor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
  return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void Processor::prepareToPlay(double rate, int)
{
  std::lock_guard lock{m_lock};
  const bool changed = rate != m_rate;
  m_rate = rate;
  m_host.configure(rate, 2, 2);
  if(changed)
  {
    ++m_generation;
    publish();
  }
}

void Processor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
  juce::ScopedNoDenormals noDenormals;
  const int frames = audio.getNumSamples();
  audio.clear();
  if(audio.getNumChannels() < 2)
    return;

  for(int i = 0; i < app::Count; i++)
    if(m_values[i])
      m_host.set(app::P(i), m_values[i]->load(std::memory_order_relaxed));
  m_host.set(app::OutChannels, 2);
  if(auto* head = getPlayHead())
    if(const auto position = head->getPosition())
      if(const auto bpm = position->getBpm())
        m_host.set(app::Tempo, *bpm);

  // The engine writes interleaved frames, a block at most at a time; it is cut
  // at each MIDI event so that notes fall on their own sample
  std::array<float, std::size_t(app::Host::block) * 2> block;
  auto* left = audio.getWritePointer(0);
  auto* right = audio.getWritePointer(1);
  int at = 0;
  const auto renderTo = [&](int end) {
    while(at < end)
    {
      const int n = std::min(app::Host::block, end - at);
      m_host.render(block.data(), n, 2);
      for(int s = 0; s < n; s++)
      {
        left[at + s] = block[std::size_t(s) * 2];
        right[at + s] = block[std::size_t(s) * 2 + 1];
      }
      at += n;
    }
  };
  for(const auto event : midi)
  {
    if(event.numBytes < 1 || event.numBytes > 3 || event.data[0] >= 0xf0)
      continue;
    renderTo(juce::jlimit(0, frames, event.samplePosition));
    m_host.midiRealtime(event.data[0], event.numBytes > 1 ? event.data[1] : 0, event.numBytes > 2 ? event.data[2] : 0);
  }
  renderTo(frames);
}

juce::AudioProcessorEditor* Processor::createEditor()
{
  return new Editor(*this);
}

void Processor::getStateInformation(juce::MemoryBlock& data)
{
  auto state = m_parameters.copyState();
  {
    std::lock_guard lock{m_lock};
    state.setProperty(filePathKey, m_filePath, nullptr);
    state.setProperty(folderPathKey, m_folderPath, nullptr);
  }
  if(const auto xml = state.createXml())
    copyXmlToBinary(*xml, data);
}

void Processor::setStateInformation(const void* data, int size)
{
  const auto xml = getXmlFromBinary(data, size);
  if(!xml || !xml->hasTagName(m_parameters.state.getType()))
    return;
  const auto state = juce::ValueTree::fromXml(*xml);
  const juce::String file = state.getProperty(filePathKey).toString();
  const juce::String folder = state.getProperty(folderPathKey).toString();
  m_parameters.replaceState(state);

  ++m_fileRequest;
  ++m_folderRequest;
  {
    std::lock_guard lock{m_lock};
    // The paths stay even when the sound is not there, so that saving again keeps them
    m_filePath = file;
    m_folderPath = folder;
    m_file.reset();
    m_folder.clear();
    m_error.clear();
    ++m_generation;
    publish();
  }
  // Done before returning: an offline render may start right after
  if(file.isNotEmpty())
    load(juce::File(file), false, m_fileRequest.load());
  if(folder.isNotEmpty())
    load(juce::File(folder), true, m_folderRequest.load());
}

void Processor::open(const juce::File& path)
{
  const bool folder = path.isDirectory();
  const auto request = folder ? ++m_folderRequest : ++m_fileRequest;
  ++m_loading;
  sendChangeMessage();
  m_pool.addJob([this, path, folder, request] {
    // Chosen by hand: the source follows, told to the DAW from its message thread
    if(load(path, folder, request))
    {
      m_toSelect = folder ? app::FolderSource : app::FileSource;
      triggerAsyncUpdate();
    }
    --m_loading;
    sendChangeMessage();
  });
}

void Processor::openNow(const juce::File& path)
{
  const bool folder = path.isDirectory();
  if(load(path, folder, folder ? ++m_folderRequest : ++m_fileRequest))
    select(folder ? app::FolderSource : app::FileSource);
}

bool Processor::load(const juce::File& path, bool folder, uint64_t request)
{
  const auto& latest = folder ? m_folderRequest : m_fileRequest;

  std::vector<std::shared_ptr<app::Sound>> sounds;
  if(folder)
  {
    if(path.isDirectory())
      for(const auto& file : soundsIn(path))
      {
        if(m_closing || request != latest.load())
          return false;
        if(auto sound = readSound(file))
          sounds.push_back(std::move(sound));
      }
  }
  else if(auto sound = readSound(path))
    sounds.push_back(std::move(sound));

  std::lock_guard lock{m_lock};
  if(m_closing || request != latest.load())
    return false;
  if(sounds.empty())
  {
    m_error = "Nothing to read in " + path.getFileName();
    sendChangeMessage();
    return false;
  }
  m_error.clear();
  if(folder)
  {
    m_folderPath = path.getFullPathName();
    m_folder = std::move(sounds);
    ++m_generation;
  }
  else
  {
    m_filePath = path.getFullPathName();
    m_file = std::move(sounds.front());
  }
  publish();
  sendChangeMessage();
  return true;
}

void Processor::publish()
{
  auto library = std::make_shared<app::Library>();
  const int rate = int(std::lround(m_rate));
  if(!m_pink || int(m_pink->rate) != rate)
    m_pink = app::makePinkNoise(rate);
  library->pinkNoise = m_pink;
  // What did not change is taken from the library before, not resampled again
  if(m_file)
  {
    const bool same = m_library && m_library->file && m_resampled == m_file && m_library->file->rate == m_rate;
    library->file = same ? m_library->file : atRate(m_file, m_rate);
  }
  m_resampled = m_file;
  if(!m_folder.empty())
  {
    if(m_library && m_library->generation == m_generation)
      library->folder = m_library->folder;
    else
      for(const auto& sound : m_folder)
        library->folder.push_back(atRate(sound, m_rate));
    library->folderPath = m_folderPath.toStdString();
  }
  library->generation = m_generation;
  library->finish();
  m_library = library;
  // The engine gets its own: it keeps the one it is playing until it takes this one
  m_host.setLibrary(std::make_shared<app::Library>(*library));
}

void Processor::select(app::SoundSource source)
{
  if(auto* p = m_parameters.getParameter(app::defs[app::Source].address))
  {
    p->beginChangeGesture();
    p->setValueNotifyingHost(p->convertTo0to1(float(source)));
    p->endChangeGesture();
  }
}

std::shared_ptr<app::Sound> Processor::shownSound() const
{
  const int source = int(m_values[app::Source]->load());
  const int index = m_host.currentFile() >= 0 ? m_host.currentFile() : int(m_values[app::FolderIndex]->load());
  std::lock_guard lock{m_lock};
  if(!m_library)
    return {};
  if(source == app::FolderSource)
  {
    const auto& folder = m_library->folder;
    return folder.empty() ? nullptr : folder[std::size_t(juce::jlimit(0, int(folder.size()) - 1, index))];
  }
  return m_library->singleSound(source);
}

juce::StringArray Processor::folderNames() const
{
  std::lock_guard lock{m_lock};
  juce::StringArray names;
  for(const auto& sound : m_folder)
    names.add(juce::String::fromUTF8(sound->name.c_str()));
  return names;
}

juce::String Processor::status() const
{
  if(loading())
    return "Loading...";
  std::lock_guard lock{m_lock};
  if(m_error.isNotEmpty())
    return m_error;
  const int source = int(m_values[app::Source]->load());
  if(source == app::PinkNoiseSource)
    return "Pink noise";
  const auto& path = source == app::FolderSource ? m_folderPath : m_filePath;
  if(path.isEmpty())
    return "Drop a sound or a folder here";
  const bool there = source == app::FolderSource ? !m_folder.empty() : m_file != nullptr;
  return juce::File(path).getFileName() + (there ? "" : " (missing)");
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
  return new krumbplug::Processor();
}
