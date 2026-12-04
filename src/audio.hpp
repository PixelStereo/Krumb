#pragma once
#include "host.hpp"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QByteArray>
#include <QIODevice>
#include <QObject>
#include <memory>

namespace app
{
struct AudioSettings
{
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

std::shared_ptr<Sound> makeNoise(bool pink, int rate);

//! Decodes sound files (whatever Qt Multimedia reads: WAV, AIFF, MP3, FLAC…)
//! at \p rate, in all their channels
class SoundLoader : public QObject
{
  Q_OBJECT
public:
  explicit SoundLoader(QObject* parent = nullptr) : QObject(parent) { }
  void loadFile(const QString& path, double rate);
  //! Every sound of a folder, in natural order
  void loadFolder(const QString& dir, double rate);
  static QStringList extensions();
signals:
  void fileLoaded(std::shared_ptr<Sound> sound);
  void folderLoaded(QString dir, std::vector<std::shared_ptr<Sound>> sounds);
  void failed(QString message);

private:
  void decode(const QString& path, double rate, std::function<void(std::shared_ptr<Sound>)> done);
};
}
