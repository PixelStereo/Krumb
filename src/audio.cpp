#include "audio.hpp"

#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QMediaDevices>
#include <QSettings>
#include <QUrl>

#include <algorithm>
#include <array>
#include <bit>
#include <random>

namespace app
{
std::shared_ptr<Sound> makeNoise(bool pink, int rate)
{
  auto sound = std::make_shared<Sound>();
  sound->name = pink ? "Pink noise" : "White noise";
  sound->rate = rate;
  auto& samples = sound->data.emplace_back(std::size_t(rate) * 8);
  std::mt19937 engine(0x4b52554du);
  const auto white = [&] { return double(engine()) / double(engine.max()) * 2. - 1.; };
  // Sum independently refreshed bands at octave-spaced intervals (Voss–McCartney).
  std::array<double, 16> bands;
  double sum = 0.;
  for(auto& band : bands)
    sum += band = white();
  for(std::size_t i = 0; i < samples.size(); ++i)
  {
    if(pink)
    {
      const auto band = std::countr_zero(i + 1);
      if(band < int(bands.size()))
      {
        sum -= bands[band];
        sum += bands[band] = white();
      }
      samples[i] = float((sum + white()) * 0.045);
    }
    else
      samples[i] = float(white() * 0.16);
  }
  sound->finish();
  return sound;
}

void AudioSettings::load()
{
  QSettings s;
  device = s.value("audio/device").toByteArray();
  rate = s.value("audio/rate", 0).toInt();
  channels = s.value("audio/channels", 2).toInt();
  bufferMs = s.value("audio/buffer", 50).toInt();
}
void AudioSettings::save() const
{
  QSettings s;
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
  m_format = f;
  m_host.configure(f.sampleRate());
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

QStringList SoundLoader::extensions()
{
  return {"wav", "w64", "aif", "aiff", "aifc", "caf", "flac", "mp3", "ogg", "opus", "m4a"};
}

void SoundLoader::decode(
    const QString& path, double rate, std::function<void(std::shared_ptr<Sound>)> done)
{
  auto* decoder = new QAudioDecoder(this);
  QAudioFormat f;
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
  connect(decoder, &QAudioDecoder::bufferReady, this, [decoder, sound, source_rate] {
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
      dst.reserve(dst.size() + n);
      for(int i = 0; i < n; i++)
        dst.push_back(sample(i * ch + c));
    }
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
      if(*source_rate > 0 && *source_rate != int(rate))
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
      [this, decoder, sound, finished, done](QAudioDecoder::Error) {
        if(std::exchange(*finished, true))
          return;
        emit failed(decoder->errorString());
        decoder->deleteLater();
        done(nullptr);
      });
  decoder->start();
}

void SoundLoader::loadFile(const QString& path, double rate)
{
  decode(path, rate, [this](std::shared_ptr<Sound> s) {
    if(s)
      emit fileLoaded(std::move(s));
  });
}

void SoundLoader::loadFolder(const QString& dir, double rate)
{
  QStringList filters;
  for(const auto& e : extensions())
    filters << "*." + e;
  QStringList files = QDir(dir).entryList(filters, QDir::Files | QDir::Readable, QDir::Name);
  QCollator collator;
  collator.setNumericMode(true);
  std::sort(files.begin(), files.end(), collator);

  struct State
  {
    QStringList files;
    int at{0};
    std::vector<std::shared_ptr<Sound>> sounds;
  };
  auto state = std::make_shared<State>();
  state->files = files;
  auto step = std::make_shared<std::function<void()>>();
  *step = [this, dir, rate, state, step] {
    if(state->at >= state->files.size())
    {
      emit folderLoaded(dir, std::move(state->sounds));
      return;
    }
    const QString name = state->files[state->at++];
    decode(QDir(dir).filePath(name), rate, [state, step](std::shared_ptr<Sound> s) {
      if(s)
        state->sounds.push_back(std::move(s));
      (*step)();
    });
  };
  (*step)();
}
}
