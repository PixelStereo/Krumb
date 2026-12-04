#include <Bela.h>
#include <libraries/Midi/Midi.h>
#include <sndfile.h>

#include "host.hpp"
#include "osc.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace
{
namespace fs = std::filesystem;
std::unique_ptr<app::Host> host;
std::unique_ptr<Midi> midi;
std::unique_ptr<bela::Osc> osc;
std::vector<float> output;
std::shared_ptr<Granola::LiveAudio> live;
uint64_t inputFrame{};

std::string trim(std::string_view text)
{
  const auto first = text.find_first_not_of(" \t\r");
  if(first == text.npos)
    return {};
  return std::string{text.substr(first, text.find_last_not_of(" \t\r") - first + 1)};
}

unsigned port(const std::string& value)
{
  std::size_t parsed{};
  const auto number = std::stoul(value, &parsed);
  if(parsed != value.size() || number > 65535)
    throw std::runtime_error("expected a port from 0 to 65535");
  return number;
}

double parameter(const app::Def& def, const std::string& value)
{
  if(def.keys)
  {
    std::string_view keys{def.keys};
    for(int index = 0; !keys.empty(); ++index)
    {
      const auto comma = keys.find(',');
      if(keys.substr(0, comma) == value)
        return index;
      keys.remove_prefix(comma == keys.npos ? keys.size() : comma + 1);
    }
  }

  std::size_t parsed{};
  const auto number = std::stod(value, &parsed);
  if(parsed != value.size() || !std::isfinite(number) || number < def.min || number > def.max
     || (def.kind != app::Kind::Float && number != std::trunc(number)))
    throw std::runtime_error("invalid value for " + std::string{def.address});
  return number;
}

std::shared_ptr<app::Sound> loadSound(const fs::path& path, double rate, std::size_t& budget)
{
  SF_INFO info{};
  std::unique_ptr<SNDFILE, decltype(&sf_close)> file{sf_open(path.c_str(), SFM_READ, &info), sf_close};
  if(!file || info.frames < 1 || info.channels < 1 || info.channels > 64 || info.samplerate < 1)
    throw std::runtime_error("cannot decode " + path.string());

  const double ratio = info.samplerate / rate;
  const auto frames = std::max(1., std::round(double(info.frames) / ratio));
  if(frames > budget / info.channels || double(info.frames) * info.channels > budget)
    throw std::runtime_error("sample memory limit exceeded at " + path.string());

  const auto count = static_cast<std::size_t>(frames);
  std::vector<float> samples(static_cast<std::size_t>(info.frames) * info.channels);
  if(sf_readf_float(file.get(), samples.data(), info.frames) != info.frames)
    throw std::runtime_error("incomplete audio data in " + path.string());

  auto sound = std::make_shared<app::Sound>();
  sound->name = path.filename().string();
  sound->path = path.string();
  sound->rate = rate;
  sound->data.resize(info.channels);
  for(int channel = 0; channel < info.channels; ++channel)
  {
    auto& data = sound->data[channel];
    data.resize(count);
    for(std::size_t i = 0; i < count; ++i)
    {
      const auto position = std::min(double(i) * ratio, double(info.frames - 1));
      const auto first = static_cast<std::size_t>(position);
      const auto next = std::min(first + 1, static_cast<std::size_t>(info.frames - 1));
      data[i] = std::lerp(samples[first * info.channels + channel],
                          samples[next * info.channels + channel], float(position - first));
    }
  }
  budget -= count * info.channels;
  return sound;
}

void configure(BelaContext* context)
{
  if(!context->audioOutChannels || !context->audioFrames || context->audioSampleRate <= 0)
    throw std::runtime_error("Bela audio output is unavailable");

  std::ifstream config{"krumb.conf"};
  if(!config)
    throw std::runtime_error("cannot open krumb.conf in the Bela project directory");

  auto engine = std::make_unique<app::Host>();
  engine->set(app::OutChannels, std::min(2u, context->audioOutChannels));
  fs::path sample, folder;
  std::string midiPort, line;
  unsigned oscPort = 9000, queryPort = 9001, historySeconds = 0;
  unsigned lineNumber = 0;
  while(std::getline(config, line))
  {
    ++lineNumber;
    const auto entry = trim(line);
    if(entry.empty() || entry.front() == '#')
      continue;
    const auto separator = entry.find('=');
    try
    {
      if(separator == entry.npos)
        throw std::runtime_error("expected key=value");
      const auto key = trim(std::string_view{entry}.substr(0, separator));
      const auto value = trim(std::string_view{entry}.substr(separator + 1));
      if(key == "sample")
        sample = value;
      else if(key == "folder")
        folder = value;
      else if(key == "midi")
        midiPort = value;
      else if(key == "live_history")
      {
        historySeconds = port(value);
        if(historySeconds != 0 && historySeconds != 5 && historySeconds != 10 && historySeconds != 20)
          throw std::runtime_error("live_history must be 0, 5, 10 or 20 seconds");
      }
      else if(key == "osc_port")
        oscPort = port(value);
      else if(key == "oscquery_port")
        queryPort = port(value);
      else
      {
        std::string_view address{key};
        if(address.starts_with("/krumb/"))
          address.remove_prefix(7);
        else if(address.starts_with('/'))
          address.remove_prefix(1);
        const auto* def = std::find_if(std::begin(app::defs), std::end(app::defs),
                                      [&](const app::Def& item) { return address == item.address; });
        if(def == std::end(app::defs))
          throw std::runtime_error("unknown setting " + key);
        engine->set(def->id, parameter(*def, value));
      }
    }
    catch(const std::exception& error)
    {
      throw std::runtime_error("krumb.conf line " + std::to_string(lineNumber) + ": " + error.what());
    }
  }
  if(config.bad())
    throw std::runtime_error("could not read krumb.conf");

  if(bool(oscPort) != bool(queryPort))
    throw std::runtime_error("set both network ports to zero to disable OSC and OSCQuery");
  const auto maxOutputs = std::min(context->audioOutChannels, unsigned(app::defs[app::OutChannels].max));
  const auto outputs = engine->get(app::OutChannels);
  if(outputs < 1 || outputs > maxOutputs)
    throw std::runtime_error("output/outputs must be between 1 and the number of Bela outputs");

  auto library = std::make_shared<app::Library>();
  auto budget = std::size_t{64} * 1024 * 1024 / sizeof(float);
  const int source = int(engine->get(app::Source));
  if(source == app::FileSource && sample.empty())
    throw std::runtime_error("set sample in krumb.conf");
  if(source == app::FolderSource && folder.empty())
    throw std::runtime_error("set folder in krumb.conf for sound/source=folder");
  if(source == app::CaptureSource)
    throw std::runtime_error("use an exported WAV as the sample for Bela");
  if(historySeconds && !context->audioInChannels)
    throw std::runtime_error("Bela audio input is unavailable");
  if(source == app::LiveSource && !historySeconds)
    throw std::runtime_error("set live_history in krumb.conf for sound/source=live");
  if(historySeconds)
  {
    library->live = std::make_shared<Granola::LiveAudio>(
        int(context->audioSampleRate), int(std::min(context->audioInChannels, 8u)),
        std::size_t(context->audioSampleRate) * (historySeconds + 5));
    engine->setLiveSeconds(int(historySeconds));
  }
  library->whiteNoise = app::makeNoise(false, int(context->audioSampleRate));
  library->pinkNoise = app::makeNoise(true, int(context->audioSampleRate));
  const auto history = library->live;
  if(!sample.empty())
    library->file = loadSound(sample, context->audioSampleRate, budget);
  if(!folder.empty())
  {
    library->folderPath = folder.string();
    std::vector<fs::path> paths;
    for(const auto& entry : fs::directory_iterator(folder))
    {
      if(!entry.is_regular_file())
        continue;
      auto extension = entry.path().extension().string();
      std::transform(extension.begin(), extension.end(), extension.begin(),
                     [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
      if(extension == ".wav" || extension == ".aif" || extension == ".aiff"
         || extension == ".flac" || extension == ".ogg")
        paths.push_back(entry.path());
    }
    std::sort(paths.begin(), paths.end());
    if(paths.empty() || paths.size() > 4096)
      throw std::runtime_error("folder must contain 1 to 4096 supported samples");
    if(engine->get(app::FolderIndex) >= paths.size())
      throw std::runtime_error("sound/file exceeds the number of samples in the folder");
    for(const auto& path : paths)
      library->folder.push_back(loadSound(path, context->audioSampleRate, budget));
  }
  const auto hasSample = bool(library->file);
  const auto folderSize = library->folder.size();
  engine->setLibrary(std::move(library));
  if(!engine->configure(context->audioSampleRate, maxOutputs, context->audioOutChannels))
    throw std::runtime_error("the effects chain is too large for the Bela output count");

  std::unique_ptr<bela::Osc> network;
  if(oscPort)
    network = std::make_unique<bela::Osc>(*engine, oscPort, queryPort, maxOutputs, hasSample, folderSize, bool(history));
  output.resize(std::size_t{context->audioFrames} * context->audioOutChannels);

  std::unique_ptr<Midi> input;
  if(!midiPort.empty())
  {
    input = std::make_unique<Midi>();
    input->enableParser(true);
    if(input->readFrom(midiPort.c_str()) < 0)
      throw std::runtime_error("cannot open MIDI input " + midiPort);
  }

  osc = std::move(network);
  midi = std::move(input);
  host = std::move(engine);
  live = history;
  inputFrame = 0;
}
}

bool setup(BelaContext* context, void*)
{
  try
  {
    configure(context);
    return true;
  }
  catch(const std::exception& error)
  {
    fprintf(stderr, "Krumb: %s\n", error.what());
    return false;
  }
}

void render(BelaContext* context, void*)
{
  if(midi)
  {
    auto* parser = midi->getParser();
    const int available = parser->numAvailableMessages();
    for(int i = 0; i < available; ++i)
    {
      const auto message = parser->getNextChannelMessage();
      if(message.getType() == kmmNoteOn || message.getType() == kmmNoteOff)
        host->midiRealtime(message.getStatusByte() | message.getChannel(),
                   message.getDataByte(0), message.getDataByte(1));
    }
  }

  const bool interleaved = context->flags & BELA_FLAG_INTERLEAVED;
  if(live)
  {
    for(unsigned frame = 0; frame < context->audioFrames; ++frame)
      for(int channel = 0; channel < live->channels; ++channel)
        live->write(inputFrame + frame, channel, interleaved ? audioRead(context, frame, channel)
                                                            : audioReadNI(context, frame, channel));
    inputFrame += context->audioFrames;
    live->publish(inputFrame);
  }

  if(interleaved)
  {
    host->render(context->audioOut, context->audioFrames, context->audioOutChannels);
    return;
  }
  host->render(output.data(), context->audioFrames, context->audioOutChannels);
  for(unsigned frame = 0; frame < context->audioFrames; ++frame)
    for(unsigned channel = 0; channel < context->audioOutChannels; ++channel)
      audioWriteNI(context, frame, channel, output[frame * context->audioOutChannels + channel]);
}

void cleanup(BelaContext*, void*)
{
  osc.reset();
  midi.reset();
  live.reset();
  host.reset();
  output.clear();
}
