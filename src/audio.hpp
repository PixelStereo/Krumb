#pragma once
#include "host.hpp"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QAudioSource>
#include <QByteArray>
#include <QIODevice>
#include <QObject>
#include <memory>
#include <utility>

namespace app
{
struct AudioSettings
{
  QByteArray inputDevice;
  int inputChannels{1};
  QByteArray device; // empty: the default output
  int rate{0};       // 0: the device's
  int channels{2};
  int bufferMs{50};

  void load();
  void save() const;
};

//! Pulls the processor's blocks into the sound card
class AudioOutput : public QIODevice
{
  Q_OBJECT
public:
  explicit AudioOutput(Host& host, QObject* parent = nullptr);
  ~AudioOutput() override;
  //! (Re)opens the output as \p s says; the rate it got is rate()
  bool start(const AudioSettings& s);
  void stop();
  int rate() const { return m_format.sampleRate(); }
  int channels() const { return m_format.channelCount(); }
  QString error() const { return m_error; }

protected:
  qint64 readData(char* data, qint64 maxlen) override;
  qint64 writeData(const char*, qint64) override { return -1; }
  qint64 bytesAvailable() const override { return 1 << 20; }

private:
  Host& m_host;
  QAudioFormat m_format;
  std::unique_ptr<QAudioSink> m_sink;
  std::vector<float> m_block;
  QString m_error;
};

std::shared_ptr<Sound> soundAtRate(const std::shared_ptr<Sound>& sound, int rate);
bool writeWave(const Sound& sound, const QString& path);
std::shared_ptr<Sound> readCaptureWave(const QString& path);

class AudioInput : public QObject
{
  Q_OBJECT
public:
  using QObject::QObject;
  bool start(const AudioSettings& settings);
  void stop();
  QByteArray deviceId() const { return m_device_id; }
  bool active() const { return bool(m_source); }
  bool recording() const { return m_recording; }
  void startRecording();
  std::shared_ptr<Sound> finishRecording();
  std::shared_ptr<Sound> recent(int seconds) const;
  double bufferedSeconds() const;
  double recordedSeconds() const;
  const auto& history() const { return m_history; }
  float takePeak() { return std::exchange(m_peak, 0.f); }
  QString error() const { return m_error; }

signals:
  void interrupted();
  void recordLimit();

private:
  void read();
  std::shared_ptr<Sound> makeSound(uint64_t startFrame, std::size_t frames, bool recording) const;
  std::unique_ptr<QAudioSource> m_source;
  QIODevice* m_stream{};
  QAudioFormat m_format;
  QByteArray m_pending, m_device_id;
  std::shared_ptr<Granola::LiveAudio> m_history;
  std::vector<float> m_take;
  int m_channels{};
  uint64_t m_written{};
  std::size_t m_maxTake{};
  bool m_recording{};
  float m_peak{};
  QString m_error;
};

//! Decodes sound files (whatever Qt Multimedia reads: WAV, AIFF, MP3, FLAC…)
//! at \p rate, in all their channels
class SoundLoader : public QObject
{
  Q_OBJECT
public:
  explicit SoundLoader(QObject* parent = nullptr) : QObject(parent) { }
  void loadFile(const QString& path, double rate, bool select = true);
  //! Every sound of a folder, in natural order
  void loadFolder(const QString& dir, double rate, bool select = true);
  void loadPaths(const QString& folder, QStringList paths, double rate, bool select);
  void invalidate() { ++m_file_request; ++m_folder_request; }
  static QStringList extensions();
signals:
  void fileLoaded(std::shared_ptr<Sound> sound, bool select);
  void fileFailed();
  void folderLoaded(QString dir, std::vector<std::shared_ptr<Sound>> sounds,
                    QStringList paths, QStringList unavailable, bool select);
  void failed(QString message);
  void progress(QString file, double part); // of the file being read, 0 to 1

private:
  uint64_t m_file_request{}, m_folder_request{};
  void decode(const QString& path, double rate, std::function<void(std::shared_ptr<Sound>)> done);
};
}
