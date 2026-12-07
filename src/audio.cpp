#include "audio.hpp"

#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QCollator>
#include <QDir>
#include <QDataStream>
#include <QSaveFile>
#include <QFileInfo>
#include <QMediaDevices>
#include <QSettings>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace app
{
void AudioSettings::load()
{
  QSettings s;
  inputDevice = s.value("audio/inputDevice").toByteArray();
  inputChannels = std::clamp(s.value("audio/inputChannels", 1).toInt(), 1, 8);
  device = s.value("audio/device").toByteArray();
  rate = s.value("audio/rate", 0).toInt();
  channels = s.value("audio/channels", 2).toInt();
  bufferMs = s.value("audio/buffer", 50).toInt();
}
void AudioSettings::save() const
{
  QSettings s;
  s.setValue("audio/inputDevice", inputDevice);
  s.setValue("audio/inputChannels", inputChannels);
  s.setValue("audio/device", device);
  s.setValue("audio/rate", rate);
  s.setValue("audio/channels", channels);
  s.setValue("audio/buffer", bufferMs);
}

AudioOutput::AudioOutput(Host& host, QObject* parent)
    : QIODevice(parent)
    , m_host{host}
{
}

AudioOutput::~AudioOutput()
{
  stop();
}

void AudioOutput::stop()
{
  if(m_sink)
  {
    m_sink->stop();
    m_sink.reset();
  }
  if(isOpen())
    close();
}

bool AudioOutput::start(const AudioSettings& s)
{
  stop();
  m_error.clear();
  QAudioDevice device = QMediaDevices::defaultAudioOutput();
  for(const auto& d : QMediaDevices::audioOutputs())
    if(!s.device.isEmpty() && d.id() == s.device)
      device = d;
  if(device.isNull())
  {
    m_error = tr("No audio output");
    return false;
  }

  QAudioFormat f = device.preferredFormat();
  if(s.rate > 0)
    f.setSampleRate(s.rate);
  if(f.sampleRate() <= 0)
    f.setSampleRate(48000);
  f.setChannelCount(std::clamp(s.channels, 1, std::max(device.maximumChannelCount(), 1)));
  f.setSampleFormat(QAudioFormat::Float);
  if(!device.isFormatSupported(f))
  {
    f.setSampleFormat(QAudioFormat::Int16);
    if(!device.isFormatSupported(f))
    {
      m_error = tr("%1 cannot play %2 channels at %3 Hz").arg(device.description()).arg(f.channelCount()).arg(f.sampleRate());
      return false;
    }
  }
  if(!m_host.configure(f.sampleRate(), 0, f.channelCount()))
  {
    m_error = tr("The effects chain is too large for %1 output channels. Reduce the output count or remove an effect.").arg(f.channelCount());
    return false;
  }
  m_format = f;
  m_sink = std::make_unique<QAudioSink>(device, m_format);
  const int buffer_frames = std::max(256, f.sampleRate() * s.bufferMs / 1000);
  m_sink->setBufferSize(buffer_frames * f.bytesPerFrame());
  // What readData converts to Int16 never needs to grow on the audio thread
  m_block.assign(std::size_t(buffer_frames) * 4 * f.channelCount(), 0.f);
  open(QIODevice::ReadOnly);
  m_sink->start(this);
  if(m_sink->error() != QAudio::NoError)
  {
    m_error = tr("The audio output did not start");
    return false;
  }
  return true;
}

qint64 AudioOutput::readData(char* data, qint64 maxlen)
{
  const int channels = std::max(m_format.channelCount(), 1);
  const int frame_bytes = m_format.bytesPerFrame();
  if(frame_bytes <= 0)
    return 0;
  const int frames = int(maxlen / frame_bytes);
  if(frames <= 0)
    return 0;
  if(m_format.sampleFormat() == QAudioFormat::Float)
  {
    m_host.render(reinterpret_cast<float*>(data), frames, channels);
    return qint64(frames) * frame_bytes;
  }
  const std::size_t samples = std::size_t(frames) * channels;
  if(samples > m_block.size())
    return 0; // more than the sink ever asks for: nothing, rather than an allocation
  m_host.render(m_block.data(), frames, channels);
  auto* o = reinterpret_cast<qint16*>(data);
  for(std::size_t i = 0; i < samples; i++)
    o[i] = qint16(std::clamp(m_block[i], -1.f, 1.f) * 32767.f);
  return qint64(frames) * frame_bytes;
}

std::shared_ptr<Sound> soundAtRate(const std::shared_ptr<Sound>& sound, int rate)
{
  if(rate <= 0 || sound->rate == rate)
    return sound;

  auto result = std::make_shared<Sound>();
  result->name = sound->name;
  result->path = sound->path;
  result->rate = rate;
  const double step = sound->rate / rate;
  for(const auto& src : sound->data)
  {
    auto& dst = result->data.emplace_back(std::size_t(src.size() / step));
    for(std::size_t i = 0; i < dst.size(); ++i)
    {
      const double x = i * step;
      const auto a = std::size_t(x);
      const auto b = std::min(a + 1, src.size() - 1);
      dst[i] = src[a] + float(x - a) * (src[b] - src[a]);
    }
  }
  result->finish();
  return result;
}

bool writeWave(const Sound& sound, const QString& path)
{
  const auto channels = quint16(sound.channels());
  const auto rate = quint32(sound.rate);
  const auto bytes = quint32(sound.frames() * channels * sizeof(float));
  QSaveFile file(path);
  if(!file.open(QIODevice::WriteOnly))
    return false;
  QDataStream out(&file);
  out.setByteOrder(QDataStream::LittleEndian);
  out.setFloatingPointPrecision(QDataStream::SinglePrecision);
  // WAVE_FORMAT_IEEE_FLOAT preserves the samples used by the engine.
  out.writeRawData("RIFF", 4);
  out << quint32(bytes + 48);
  out.writeRawData("WAVEfmt ", 8);
  out << quint32(16) << quint16(3) << channels << rate << quint32(rate * channels * 4)
      << quint16(channels * 4) << quint16(32);
  out.writeRawData("fact", 4);
  out << quint32(4) << quint32(sound.frames());
  out.writeRawData("data", 4);
  out << bytes;
  QByteArray block;
  QDataStream samples(&block, QIODevice::WriteOnly);
  samples.setByteOrder(QDataStream::LittleEndian);
  samples.setFloatingPointPrecision(QDataStream::SinglePrecision);
  for(std::size_t start = 0; start < sound.frames(); start += 4096)
  {
    samples.device()->seek(0);
    for(std::size_t i = start; i < std::min(start + 4096, sound.frames()); ++i)
      for(const auto& channel : sound.data)
        samples << channel[i];
    if(out.writeRawData(block.constData(), int(samples.device()->pos())) < 0)
      return false;
  }
  return out.status() == QDataStream::Ok && file.commit();
}

std::shared_ptr<Sound> readCaptureWave(const QString& path)
{
  QFile file(path);
  if(!file.open(QIODevice::ReadOnly) || file.read(4) != "RIFF" || !file.seek(8) || file.read(4) != "WAVE")
    return {};

  QDataStream in(&file);
  in.setByteOrder(QDataStream::LittleEndian);
  in.setFloatingPointPrecision(QDataStream::SinglePrecision);
  quint16 format{}, channels{}, bits{}, alignment{};
  quint32 rate{};
  while(file.bytesAvailable() >= 8)
  {
    const auto id = file.read(4);
    quint32 length{};
    in >> length;
    if(length > file.bytesAvailable())
      return {};
    const auto next = file.pos() + length + (length & 1);
    if(id == "fmt " && length >= 16)
    {
      quint32 byteRate{};
      in >> format >> channels >> rate >> byteRate >> alignment >> bits;
    }
    else if(id == "data")
    {
      if(format != 3 || channels < 1 || channels > 8 || rate < 1 || rate > 768000
         || bits != 32 || alignment != channels * 4 || length % alignment != 0
         || length < 8u * alignment || length > 128u * 1024u * 1024u)
        return {};
      auto sound = std::make_shared<Sound>();
      sound->path = path.toStdString();
      sound->rate = rate;
      sound->data.assign(channels, std::vector<float>(length / alignment));
      for(std::size_t start = 0; start < sound->frames(); start += 4096)
      {
        const auto frames = std::min<std::size_t>(4096, sound->frames() - start);
        const auto bytes = file.read(qint64(frames * alignment));
        if(bytes.size() != qint64(frames * alignment))
          return {};
        QDataStream samples(bytes);
        samples.setByteOrder(QDataStream::LittleEndian);
        samples.setFloatingPointPrecision(QDataStream::SinglePrecision);
        for(std::size_t frame = start; frame < start + frames; ++frame)
          for(auto& channel : sound->data)
          {
            float sample{};
            samples >> sample;
            channel[frame] = std::isfinite(sample) ? sample : 0.f;
          }
      }
      sound->finish();
      return sound;
    }
    if(!file.seek(next))
      return {};
  }
  return {};
}

bool AudioInput::start(const AudioSettings& settings)
{
  stop();
  m_error.clear();
  auto device = QMediaDevices::defaultAudioInput();
  if(!settings.inputDevice.isEmpty())
  {
    device = {};
    for(const auto& input : QMediaDevices::audioInputs())
      if(input.id() == settings.inputDevice)
        device = input;
  }
  if(device.isNull())
  {
    m_error = tr("Audio input is unavailable");
    return false;
  }
  m_format = device.preferredFormat();
  auto requested = m_format;
  requested.setChannelCount(std::clamp(settings.inputChannels, device.minimumChannelCount(),
                                      device.maximumChannelCount()));
  if(device.isFormatSupported(requested))
    m_format = requested;

  if(!m_format.isValid() || m_format.channelCount() < 1 || m_format.sampleRate() > 192000)
  {
    m_error = tr("Unsupported audio input format");
    return false;
  }
  const int channels = std::min({settings.inputChannels, m_format.channelCount(), 8});
  // Extra retention gives grains time to finish while the visible history moves.
  m_history = std::make_shared<Granola::LiveAudio>(m_format.sampleRate(), channels,
                                                 std::size_t(m_format.sampleRate()) * 25);
  m_maxTake = std::min(std::size_t(m_format.sampleRate()) * 600 * channels,
                      std::size_t(128 * 1024 * 1024) / sizeof(float)) / channels * channels;
  m_written = 0;
  m_peak = 0.f;
  m_pending.clear();

  m_source = std::make_unique<QAudioSource>(device, m_format);
  m_stream = m_source->start();
  if(!m_stream || m_source->error() != QAudio::NoError)
  {
    stop();
    m_error = tr("Could not start the audio input");
    return false;
  }
  connect(m_stream, &QIODevice::readyRead, this, &AudioInput::read);
  connect(m_source.get(), &QAudioSource::stateChanged, this, [this](QAudio::State state) {
    if(m_source && state == QAudio::StoppedState && m_source->error() != QAudio::NoError)
    {
      m_error = tr("Audio input interrupted");
      emit interrupted();
    }
  }, Qt::QueuedConnection);
  m_channels = channels;
  m_device_id = device.id();
  read();
  return true;
}

void AudioInput::stop()
{
  if(m_source)
  {
    disconnect(m_source.get(), nullptr, this, nullptr);
    if(m_stream)
      disconnect(m_stream, nullptr, this, nullptr);
    m_source->stop();
  }
  m_stream = nullptr;
  m_source.reset();
  m_pending.clear();
  m_recording = false;
  m_take.clear();
  m_history.reset();
  m_written = 0;
}

void AudioInput::startRecording()
{
  if(!active() || m_recording)
    return;
  m_take.clear();
  m_recording = true;
}

void AudioInput::read()
{
  if(!m_stream || !m_history)
    return;
  m_pending += m_stream->readAll();
  const int bytesPerFrame = m_format.bytesPerFrame();
  const auto frames = m_pending.size() / bytesPerFrame;
  const int bytesPerSample = m_format.bytesPerSample();
  for(qsizetype i = 0; i < frames; ++i)
  {
    const auto* frame = m_pending.constData() + i * bytesPerFrame;
    for(int c = 0; c < m_channels; ++c)
    {
      const float input = m_format.normalizedSampleValue(frame + c * bytesPerSample);
      const float sample = std::isfinite(input) ? input : 0.f;
      m_history->write(m_written, c, sample);
      m_peak = std::max(m_peak, std::abs(sample));
      if(m_recording && m_take.size() < m_maxTake)
        m_take.push_back(sample);
    }
    ++m_written;
  }
  m_history->publish(m_written);
  m_pending.remove(0, frames * bytesPerFrame);
  if(m_recording && m_take.size() >= m_maxTake)
    emit recordLimit();
}

double AudioInput::bufferedSeconds() const
{
  return m_history ? double(m_history->available(m_written, 20)) / m_history->rate : 0.;
}

double AudioInput::recordedSeconds() const
{
  return m_recording ? double(m_take.size() / m_channels) / m_format.sampleRate() : 0.;
}

std::shared_ptr<Sound> AudioInput::makeSound(uint64_t startFrame, std::size_t frames, bool recording) const
{
  if(frames < 8)
    return {};

  auto sound = std::make_shared<Sound>();
  sound->rate = m_format.sampleRate();
  sound->data.resize(m_channels);
  for(int c = 0; c < m_channels; ++c)
  {
    auto& dst = sound->data[c];
    dst.resize(frames);
    for(std::size_t i = 0; i < frames; ++i)
    {
      dst[i] = recording ? m_take[i * m_channels + c] : m_history->sample(startFrame + i, c);
    }
  }
  sound->finish();
  return sound;
}

std::shared_ptr<Sound> AudioInput::recent(int seconds) const
{
  if(!active())
    return {};
  const auto frames = m_history->available(m_written, std::clamp(seconds, 1, 20));
  return makeSound(m_written - frames, std::size_t(frames), false);
}

std::shared_ptr<Sound> AudioInput::finishRecording()
{
  if(!std::exchange(m_recording, false))
    return {};
  auto sound = makeSound(0, m_take.size() / m_channels, true);
  m_take.clear();
  return sound;
}

QStringList SoundLoader::extensions()
{
  return {"wav", "w64", "aif", "aiff", "aifc", "caf", "flac", "mp3", "ogg", "opus", "m4a"};
}

void SoundLoader::decode(
    const QString& path, double rate, std::function<void(std::shared_ptr<Sound>)> done)
{
  auto* decoder = new QAudioDecoder(this);
  QAudioFormat f;
  if(rate > 0)
    f.setSampleRate(int(rate));
  f.setSampleFormat(QAudioFormat::Float);
  decoder->setAudioFormat(f);
  decoder->setSource(QUrl::fromLocalFile(path));

  auto sound = std::make_shared<Sound>();
  sound->name = QFileInfo(path).fileName().toStdString();
  sound->path = path.toStdString();
  sound->rate = rate;
  auto finished = std::make_shared<bool>(false);

  auto source_rate = std::make_shared<int>(int(rate));
  connect(decoder, &QAudioDecoder::bufferReady, this, [this, decoder, sound, source_rate] {
    const QAudioBuffer b = decoder->read();
    if(!b.isValid())
      return;
    const auto fmt = b.format();
    const int ch = std::clamp(fmt.channelCount(), 1, 64);
    if(sound->data.empty())
    {
      sound->data.resize(ch);
      *source_rate = fmt.sampleRate();
    }
    if(int(sound->data.size()) != ch || fmt.sampleRate() != *source_rate)
      return;
    const int n = b.frameCount();
    // Whatever the decoder gave, as floats
    const auto sample = [&](int i) -> float {
      switch(fmt.sampleFormat())
      {
        case QAudioFormat::Float: return b.constData<float>()[i];
        case QAudioFormat::Int16: return b.constData<qint16>()[i] / 32768.f;
        case QAudioFormat::Int32: return float(b.constData<qint32>()[i] / 2147483648.);
        case QAudioFormat::UInt8: return (b.constData<quint8>()[i] - 128) / 128.f;
        default: return 0.f;
      }
    };
    for(int c = 0; c < ch; c++)
    {
      auto& dst = sound->data[c];
      // Room for the whole file at once when its length is known. Never reserve
      // just this buffer: that copies all that was read, once per buffer.
      if(dst.empty() && decoder->duration() > 0)
        dst.reserve(std::size_t(double(decoder->duration()) / 1000. * fmt.sampleRate()) + std::size_t(fmt.sampleRate()));
      const auto at = dst.size();
      dst.resize(at + n);
      for(int i = 0; i < n; i++)
        dst[at + i] = sample(i * ch + c);
    }
    if(decoder->duration() > 0)
      emit progress(QString::fromStdString(sound->name),
                    std::clamp(double(decoder->position()) / double(decoder->duration()), 0., 1.));
  });
  connect(decoder, &QAudioDecoder::finished, this, [this, decoder, sound, finished, done, source_rate, rate] {
    if(std::exchange(*finished, true))
      return;
    decoder->deleteLater();
    if(sound->data.empty() || sound->frames() < 8)
    {
      emit failed(tr("Nothing to read in %1").arg(QString::fromStdString(sound->name)));
      done(nullptr);
    }
    else
    {
      // At the rate of the output: the grains read it as it plays
      if(rate <= 0)
        sound->rate = *source_rate;
      else if(*source_rate > 0 && *source_rate != int(rate))
      {
        const double ratio = double(*source_rate) / rate;
        for(auto& c : sound->data)
        {
          std::vector<float> r(std::size_t(double(c.size()) / ratio));
          for(std::size_t i = 0; i < r.size(); i++)
          {
            const double x = double(i) * ratio;
            const auto i0 = std::size_t(x);
            const float t = float(x - double(i0));
            const float a = c[i0], b2 = i0 + 1 < c.size() ? c[i0 + 1] : a;
            r[i] = a + (b2 - a) * t;
          }
          c = std::move(r);
        }
      }
      done(sound);
    }
  });
  connect(decoder, QOverload<QAudioDecoder::Error>::of(&QAudioDecoder::error), this,
      [this, decoder, sound, finished, done, rate](QAudioDecoder::Error) {
        if(std::exchange(*finished, true))
          return;
        decoder->deleteLater();
        if(auto capture = readCaptureWave(QString::fromStdString(sound->path)))
        {
          capture->name = sound->name;
          done(soundAtRate(capture, int(rate)));
          return;
        }
        emit failed(decoder->errorString());
        done(nullptr);
      });
  decoder->start();
}

void SoundLoader::loadFile(const QString& path, double rate, bool select)
{
  const auto request = ++m_file_request;
  decode(path, rate, [this, request, select](std::shared_ptr<Sound> s) {
    if(request == m_file_request)
    {
      if(s)
        emit fileLoaded(std::move(s), select);
      else
        emit fileFailed();
    }
  });
}

void SoundLoader::loadFolder(const QString& dir, double rate, bool select)
{
  QStringList filters;
  for(const auto& e : extensions())
    filters << "*." + e;
  QStringList files = QDir(dir).entryList(filters, QDir::Files | QDir::Readable, QDir::Name);
  QCollator collator;
  collator.setNumericMode(true);
  std::sort(files.begin(), files.end(), collator);
  const QDir folder(dir);
  for(auto& file : files)
    file = folder.absoluteFilePath(file);
  loadPaths(dir, std::move(files), rate, select);
}

void SoundLoader::loadPaths(const QString& dir, QStringList paths, double rate, bool select)
{
  const auto request = ++m_folder_request;
  struct State
  {
    QStringList files, unavailable;
    int at{0};
    std::vector<std::shared_ptr<Sound>> sounds;
  };
  auto state = std::make_shared<State>();
  state->files = std::move(paths);
  auto step = std::make_shared<std::function<void()>>();
  *step = [this, dir, rate, state, request, select, weak = std::weak_ptr(step)] {
    if(request != m_folder_request)
      return;
    if(state->at >= state->files.size())
    {
      emit folderLoaded(dir, std::move(state->sounds), std::move(state->files),
                        std::move(state->unavailable), select);
      return;
    }
    while(state->at < state->files.size() && !QFileInfo(state->files[state->at]).isFile())
      state->unavailable << state->files[state->at++];
    if(state->at == state->files.size())
    {
      if(const auto resume = weak.lock())
        (*resume)();
      return;
    }
    const QString path = state->files[state->at++];
    decode(path, rate, [state, path, step = weak.lock()](std::shared_ptr<Sound> s) {
      if(s)
        state->sounds.push_back(std::move(s));
      else
        state->unavailable << path;
      (*step)();
    });
  };
  (*step)();
}
}
