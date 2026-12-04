#include "mainwindow.hpp"

#include "logo.hpp"
#include "style.hpp"

#include <pxs/Theme.h>

#include <QApplication>
#include <QCommandLineParser>
#include <QFileOpenEvent>
#include <QTimer>
#include <QPointer>
#include <utility>

namespace
{
class KrumbApplication final : public QApplication
{
public:
  using QApplication::QApplication;

  void setWindow(app::MainWindow& window)
  {
    m_window = &window;
    if(!m_pending.isEmpty())
      m_window->openPath(std::exchange(m_pending, {}));
  }

protected:
  bool event(QEvent* event) override
  {
    if(event->type() != QEvent::FileOpen)
      return QApplication::event(event);
    const auto path = static_cast<QFileOpenEvent*>(event)->file();
    if(!path.isEmpty())
    {
      if(m_window)
        m_window->openPath(path);
      else
        m_pending = path;
    }
    return true;
  }

private:
  QPointer<app::MainWindow> m_window;
  QString m_pending;
};
}

int main(int argc, char** argv)
{
  KrumbApplication a(argc, argv);
  a.setApplicationName("Krumb");
  a.setApplicationVersion(KRUMB_VERSION);
  a.setApplicationDisplayName(KRUMB_NAME);
  a.setOrganizationName("Pixel Stereo");

  a.setWindowIcon(app::appIcon());
  pxs::apply(a, app::palette(), app::styleSheet());

  QCommandLineParser parser;
  parser.addPositionalArgument("sound", "A sound file to open");
  QCommandLineOption save("save-project", "Save a project there after a second and a half, then quit", "dir");
  parser.addOption(save);
  QCommandLineOption shot("screenshot", "Save the window to a PNG after a second, then quit", "file");
  parser.addOption(shot);
  QCommandLineOption size("size", "Set the initial window size, as 1216x720", "WxH");
  parser.addOption(size);
  QCommandLineOption dock("dock", "Open a dock (presets, midi or fx) after a third of a second, and tell the width of the controls before and after", "which");
  parser.addOption(dock);
  parser.process(a);

  app::MainWindow w;
  QSize at(1216, 720);
  if(parser.isSet(size))
  {
    const auto wh = parser.value(size).split('x');
    if(wh.size() == 2)
      at = {wh[0].toInt(), wh[1].toInt()};
  }
  w.setFixedWidth(at.expandedTo(w.minimumSizeHint()).width());
  w.resize(at.expandedTo(w.minimumSizeHint()));
  w.show();
  a.setWindow(w);
  if(!parser.positionalArguments().isEmpty())
    w.openPath(parser.positionalArguments().first());
  if(parser.isSet(dock))
  {
    const int before = w.centralWidth(), window = w.width();
    QTimer::singleShot(300, [&, before, window] {
      w.openDock(parser.value(dock));
      QTimer::singleShot(600, [&, before, window] {
        qInfo("controls %d -> %d, window %d -> %d", before, w.centralWidth(), window, w.width());
      });
    });
  }
  if(parser.isSet(save))
    QTimer::singleShot(2500, [&] { w.saveTo(parser.value(save)); a.quit(); });
  if(parser.isSet(shot))
    QTimer::singleShot(parser.isSet(dock) ? 1500 : 1200, [&] { w.capture().save(parser.value(shot)); a.quit(); });
  return a.exec();
}
