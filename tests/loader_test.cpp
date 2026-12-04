// Decodes a file with SoundLoader and prints what it got
#include "../src/audio.hpp"

#include <QCoreApplication>
#include <QTimer>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>

int main(int argc, char** argv)
{
  QCoreApplication a(argc, argv);
  app::SoundLoader l;
  if(argc == 2 && QString::fromLocal8Bit(argv[1]) == "--capture-roundtrip")
  {
    QTemporaryDir directory;
    app::Sound sound;
    sound.rate = 44100;
    sound.data = {std::vector<float>(5003, 0.25f), std::vector<float>(5003, -0.5f)};
    const auto path = directory.filePath("capture.wav");
    if(!directory.isValid() || !app::writeWave(sound, path))
      return 1;
    const auto decoded = app::readCaptureWave(path);
    return decoded && decoded->rate == sound.rate && decoded->data == sound.data ? 0 : 1;
  }
  if(argc < 2)
    return 1;

  QObject::connect(&l, &app::SoundLoader::fileLoaded, [&](std::shared_ptr<app::Sound> s) {
    std::printf("%s: %d ch, %zu frames, rate %g, %.3f s\n", s->name.c_str(), s->channels(), s->frames(), s->rate, s->seconds());
    const auto& d = s->data[0];
    for(std::size_t i = 0; i < d.size(); i += std::max(std::size_t(1), d.size() / 10))
    {
      float pk = 0;
      for(std::size_t j = i; j < std::min(d.size(), i + 480); j++)
        pk = std::max(pk, std::abs(d[j]));
      std::printf("  at %.2fs peak %.3f\n", double(i) / s->rate, pk);
    }
    a.quit();
  });
  QObject::connect(&l, &app::SoundLoader::failed, [&](QString m) { std::printf("failed: %s\n", qPrintable(m)); a.quit(); });
  l.loadFile(argv[1], argc > 2 ? atof(argv[2]) : 48000);
  QTimer::singleShot(15000, &a, &QCoreApplication::quit);
  return a.exec();
}
