// Decodes a file with SoundLoader and prints what it got
#include "../src/audio.hpp"

#include <QCoreApplication>
#include <QTimer>
#include <cmath>
#include <cstdio>

int main(int argc, char** argv)
{
  QCoreApplication a(argc, argv);
  app::SoundLoader l;
  QObject::connect(&l, &app::SoundLoader::fileLoaded, [&](std::shared_ptr<app::Sound> s) {
    std::printf("%s: %d ch, %zu frames, rate %g, %.3f s\n", s->name.c_str(), s->channels(), s->frames(), s->rate, s->seconds());
    const auto& d = s->data[0];
    for(std::size_t i = 0; i < d.size(); i += d.size() / 10)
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
