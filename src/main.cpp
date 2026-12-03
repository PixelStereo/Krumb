#include "mainwindow.hpp"

#include <pxs/Theme.h>

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char** argv)
{
  QApplication a(argc, argv);
  a.setApplicationName("Krumb");
  a.setApplicationVersion(KRUMB_VERSION);
  a.setApplicationDisplayName(KRUMB_NAME);
  a.setOrganizationName("Pixel Stereo");

  auto palette = pxs::graphite();
  palette.link = QColor("#F2B705"); // Krumb yellow
  palette.fill = QColor("#F2B705");
  pxs::apply(a, palette);

  QCommandLineParser parser;
  parser.addPositionalArgument("sound", "A sound file to open");
  QCommandLineOption save("save-project", "Save a project there after a second and a half, then quit", "dir");
  parser.addOption(save);
  QCommandLineOption shot("screenshot", "Save the window to a PNG after a second, then quit", "file");
  parser.addOption(shot);
  parser.process(a);

  app::MainWindow w;
  w.resize(1180, 760);
  w.show();
  if(!parser.positionalArguments().isEmpty())
    w.openPath(parser.positionalArguments().first());
  if(parser.isSet(save))
    QTimer::singleShot(2500, [&] { w.saveTo(parser.value(save)); a.quit(); });
  if(parser.isSet(shot))
    QTimer::singleShot(1200, [&] { w.grab().save(parser.value(shot)); a.quit(); });
  return a.exec();
}
