#include "mainwindow.hpp"

#include <pxs/core/tree/parameter.h>
#include <pxs/core/tree/preset.h>

#include <QAction>
#include <QApplication>
#include <QSettings>
#include <QFileInfo>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMediaDevices>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QStatusBar>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace app
{
namespace
{
QStringList split(const char* s) { return s ? QString(s).split(',') : QStringList{}; }
QString path(const Def& d) { return QStringLiteral("/krumb/") + d.address; }

// The computer keyboard as a piano: a row of keys from C4
int noteOfKey(int key)
{
  static const QList<int> keys = {Qt::Key_A, Qt::Key_W, Qt::Key_S, Qt::Key_E, Qt::Key_D, Qt::Key_F,
      Qt::Key_T, Qt::Key_G, Qt::Key_Y, Qt::Key_H, Qt::Key_U, Qt::Key_J, Qt::Key_K};
  const int i = keys.indexOf(key);
  return i < 0 ? -1 : 60 + i;
}
}

MainWindow::MainWindow()
{
  setWindowTitle(QApplication::applicationDisplayName());
  setAcceptDrops(true);

  m_audio = std::make_unique<AudioOutput>(m_host);
  m_osc = std::make_unique<pxs::OscService>(&m_tree, "Krumb", this);

  build();
  declare();

  m_audio_settings.load();
  m_midi_name = QSettings().value("midi/input").toString();
  startAudio();
  openMidi();

  if(m_osc->start(0, 0))
    m_osc_status->setText(tr("OSC %1 · OSCQuery %2").arg(m_osc->oscPort()).arg(m_osc->httpPort()));

  connect(&m_loader, &SoundLoader::fileLoaded, this, [this](std::shared_ptr<Sound> s) {
    auto lib = std::make_shared<Library>(*m_lib);
    lib->file = std::move(s);
    setLibrary(lib);
  });
  connect(&m_loader, &SoundLoader::folderLoaded, this,
      [this](QString dir, std::vector<std::shared_ptr<Sound>> sounds) {
        auto lib = std::make_shared<Library>(*m_lib);
        lib->folderPath = dir.toStdString();
        lib->folder = std::move(sounds);
        lib->generation++;
        setLibrary(lib);
        if(!lib->folder.empty() && m_host.get(Source) < 0.5 && !m_loading_project)
          set(Source, 1, From::Panel);
      });
  connect(&m_loader, &SoundLoader::failed, this, [this](const QString& m) { statusBar()->showMessage(m, 8000); });

  connect(&m_timer, &QTimer::timeout, this, [this] {
    showSound();
    m_wave->sync();
    m_host.collect();
  });
  m_timer.start(33);
}

MainWindow::~MainWindow()
{
  m_osc->stop();
  m_audio->stop();
}

void MainWindow::closeEvent(QCloseEvent* e)
{
  QSettings().setValue("midi/input", m_midi_name);
  e->accept();
}

// ------------------------------------------------------------------ UI
void MainWindow::build()
{
  auto* file = menuBar()->addMenu(tr("File"));
  file->addAction(tr("New project"), QKeySequence::New, this, &MainWindow::newProject);
  file->addAction(tr("Open project…"), QKeySequence::Open, this, &MainWindow::openProject);
  file->addAction(tr("Save project"), QKeySequence::Save, this, [this] { saveProject(false); });
  file->addAction(tr("Save project as…"), QKeySequence::SaveAs, this, [this] { saveProject(true); });
  file->addSeparator();
  file->addAction(tr("Open sound file…"), this, &MainWindow::chooseFile);
  file->addAction(tr("Open folder of sounds…"), this, &MainWindow::chooseFolder);
  auto* audio = menuBar()->addMenu(tr("Audio"));
  audio->addAction(tr("Audio and MIDI settings…"), this, &MainWindow::audioSettings);

  auto* central = new QWidget;
  auto* root = new QVBoxLayout(central);
  setCentralWidget(central);

  // The Sound row
  auto* sound = new QGroupBox(tr("Sound"));
  sound->setObjectName("section");
  auto* srow = new QHBoxLayout(sound);
  auto* openFile = new QPushButton(tr("Open file…"));
  connect(openFile, &QPushButton::clicked, this, &MainWindow::chooseFile);
  auto* openFolder = new QPushButton(tr("Open folder…"));
  connect(openFolder, &QPushButton::clicked, this, &MainWindow::chooseFolder);
  srow->addWidget(openFile);
  srow->addWidget(openFolder);

  m_wave = new WaveformView(m_host);
  connect(m_wave, &WaveformView::valueEdited, this, [this](int p, double v) { set(P(p), v, From::Panel); });

  const auto addChoice = [&](QBoxLayout* into, const Def& d) {
    auto* box = new QVBoxLayout;
    auto* cap = new QLabel(d.label);
    cap->setObjectName("caption");
    auto* c = new QComboBox;
    c->addItems(split(d.labels));
    c->setToolTip(d.help);
    c->setCurrentIndex(int(d.def));
    const P id = d.id;
    connect(c, &QComboBox::activated, this, [this, id](int i) { set(id, i, From::Panel); });
    m_refresh[id] = [c](double v) { QSignalBlocker b(c); c->setCurrentIndex(int(v)); };
    box->addWidget(cap);
    box->addWidget(c);
    into->addLayout(box);
  };
  const auto addKnob = [&](const Def& d, bool dial) {
    auto* k = new Knob(d.label, d.min, d.max, d.def, d.decimals, d.skew, dial);
    k->setToolTip(d.help);
    const P id = d.id;
    connect(k, &Knob::edited, this, [this, id](double v) { set(id, v, From::Panel); });
    m_refresh[id] = [k](double v) { k->setValue(v); };
    return k;
  };

  addChoice(srow, defs[Source]);
  {
    auto* box = new QVBoxLayout;
    auto* cap = new QLabel(tr("Sound in folder"));
    cap->setObjectName("caption");
    m_files = new QComboBox;
    m_files->setMinimumWidth(160);
    connect(m_files, &QComboBox::activated, this, [this](int i) { set(FolderIndex, i, From::Panel); });
    box->addWidget(cap);
    box->addWidget(m_files);
    srow->addLayout(box);
    m_refresh[FolderIndex] = [this](double v) {
      QSignalBlocker b(m_files);
      m_files->setCurrentIndex(int(v));
    };
  }
  addChoice(srow, defs[SoundOrder]);
  addChoice(srow, defs[ScanFolder]);
  srow->addWidget(addKnob(defs[SrcChannels], false));
  srow->addWidget(addKnob(defs[ChannelOffset], false));
  srow->addStretch();
  root->addWidget(sound);
  root->addWidget(m_wave, 1);

  // The five panels
  auto* sections = new QHBoxLayout;
  root->addLayout(sections);
  const char* order[] = {"Play", "Grain", "Pitch", "Output", "Window"};
  for(const char* name : order)
  {
    auto* box = new QGroupBox(name);
    box->setObjectName("section");
    auto* grid = new QGridLayout(box);
    grid->setSpacing(2);
    int col = 0, row = 0, extra = 100;
    for(const Def& d : defs)
    {
      if(QString(d.section) != name || (d.id == WinX || d.id == WinY))
        continue;
      const P id = d.id;
      if(d.kind == Kind::Float || d.kind == Kind::Int)
      {
        grid->addWidget(addKnob(d, d.kind == Kind::Float), row, col);
        if(++col == 3)
          col = 0, row++;
      }
      else if(d.kind == Kind::Bool)
      {
        auto* c = new QCheckBox(d.label);
        c->setToolTip(d.help);
        c->setChecked(d.def > 0.5);
        connect(c, &QCheckBox::toggled, this, [this, id](bool on) { set(id, on ? 1. : 0., From::Panel); });
        m_refresh[id] = [c](double v) { QSignalBlocker b(c); c->setChecked(v > 0.5); };
        grid->addWidget(c, extra++, 0, 1, 3);
      }
      else
      {
        auto* c = new QComboBox;
        c->setToolTip(d.help);
        c->addItems(split(d.labels));
        c->setCurrentIndex(int(d.def));
        connect(c, &QComboBox::activated, this, [this, id](int i) { set(id, i, From::Panel); });
        m_refresh[id] = [c](double v) { QSignalBlocker b(c); c->setCurrentIndex(int(v)); };
        auto* cap = new QLabel(d.label);
        cap->setObjectName("caption");
        grid->addWidget(cap, extra++, 0, 1, 3);
        grid->addWidget(c, extra++, 0, 1, 3);
      }
    }
    if(QString(name) == "Play")
    {
      auto* trig = new QPushButton(tr("Trigger"));
      trig->setToolTip(tr("Plays one grain each time it is pressed"));
      connect(trig, &QPushButton::pressed, this, [this] { m_host.trigger(); });
      grid->addWidget(trig, extra++, 0, 1, 3);
    }
    if(QString(name) == "Window")
    {
      m_window = new WindowView;
      connect(m_window, &WindowView::edited, this, [this](double x, double y) {
        set(WinX, x, From::Panel);
        set(WinY, y, From::Panel);
      });
      grid->addWidget(m_window, extra++, 0, 1, 3);
    }
    grid->setRowStretch(999, 1);
    sections->addWidget(box, name == QString("Window") ? 0 : 1);
  }

  m_status = new QLabel;
  m_osc_status = new QLabel;
  statusBar()->addWidget(m_status, 1);
  statusBar()->addPermanentWidget(m_osc_status);

  // The presets: pxs's library, with its fade time in seconds, over the tree
  m_presets = new pxs::presetview::PresetView(m_tree);
  auto* dock = new QDockWidget(tr("Presets"));
  dock->setWidget(m_presets);
  dock->setObjectName("presets");
  addDockWidget(Qt::RightDockWidgetArea, dock);
  menuBar()->addMenu(tr("View"))->addAction(dock->toggleViewAction());

  new QShortcut(Qt::Key_Space, this, [this] {
    set(Continuous, m_host.get(Continuous) > 0.5 ? 0. : 1., From::Panel);
  });
}

void MainWindow::declare()
{
  using namespace pxs::core::tree;
  for(const Def& d : defs)
  {
    const P id = d.id;
    const auto type = d.kind == Kind::Float  ? Parameter::Type::Float
                      : d.kind == Kind::Int  ? Parameter::Type::Int
                      : d.kind == Kind::Bool ? Parameter::Type::Bool
                                             : Parameter::Type::Choice;
    auto p = std::make_unique<Parameter>(d.address, d.label, type);
    std::vector<std::string> keys;
    for(const auto& k : split(d.keys))
      keys.push_back(k.toStdString());
    if(d.kind == Kind::Choice)
      p->choices(keys);
    else if(d.kind != Kind::Bool)
      p->range(d.min, d.max);
    pxs::core::Value def = d.kind == Kind::Choice ? pxs::core::Value(keys[std::size_t(d.def)])
                           : d.kind == Kind::Bool ? pxs::core::Value(d.def > 0.5)
                           : d.kind == Kind::Int  ? pxs::core::Value(int(d.def))
                                                  : pxs::core::Value(d.def);
    p->byDefault(def).animatable();
    p->bind(
        [this, id, kind = d.kind, keys]() -> pxs::core::Value {
          const double v = m_host.get(id);
          switch(kind)
          {
            case Kind::Bool: return pxs::core::Value(v > 0.5);
            case Kind::Int: return pxs::core::Value(int(v));
            case Kind::Choice: return pxs::core::Value(keys[std::size_t(std::clamp(int(v), 0, int(keys.size()) - 1))]);
            default: return pxs::core::Value(v);
          }
        },
        [this, id, kind = d.kind, keys](const pxs::core::Value& v) {
          double x = 0.;
          if(kind == Kind::Choice)
          {
            const auto* s = v.get<std::string>();
            if(!s)
              return;
            const auto it = std::find(keys.begin(), keys.end(), *s);
            if(it == keys.end())
              return;
            x = double(it - keys.begin());
          }
          else if(auto n = v.number())
            x = *n;
          else
            return;
          set(id, x, From::Osc);
        });
    m_tree.add(path(d).toStdString(), std::move(p)).description = d.help;
  }
  m_tree.addAction("/krumb/play/trigger", "N", [this](const pxs::core::ValueList&) {
    m_host.trigger();
    return true;
  }, "Plays one grain");
  // /krumb/midi/note <note> <velocity>: velocity 0 is a note off
  m_tree.addAction("/krumb/midi/note", "ii", [this](const pxs::core::ValueList& a) {
    if(a.size() < 2 || !a[0].number() || !a[1].number())
      return false;
    const int note = std::clamp(int(*a[0].number()), 0, 127), vel = std::clamp(int(*a[1].number()), 0, 127);
    m_host.midi(vel > 0 ? 0x90 : 0x80, uint8_t(note), uint8_t(vel));
    return true;
  }, "A MIDI note, as On MIDI says; velocity 0 releases it");
}

void MainWindow::set(P id, double value, From from)
{
  const Def& d = defs[id];
  if(!std::isfinite(value))
    return;
  value = std::clamp(value, d.min, d.max);
  if(d.kind != Kind::Float)
    value = std::round(value);
  m_host.set(id, value);
  if(from != From::Panel || id == Position || id == SampleStart || id == SampleEnd || id == Duration)
    if(m_refresh[id])
      m_refresh[id](value);
  if(from != From::Osc)
    m_tree.changed(path(d).toStdString());
  if(id == WinMode || id == WinX || id == WinY)
    m_window->set(int(m_host.get(WinMode)), m_host.get(WinX), m_host.get(WinY));
  if(id == Source || id == FolderIndex)
    showSound();
}

// --------------------------------------------------------------- audio
void MainWindow::startAudio()
{
  if(!m_audio->start(m_audio_settings))
    statusBar()->showMessage(m_audio->error(), 10000);
  else
    m_status->setText(tr("%1 Hz, %2 channels").arg(m_audio->rate()).arg(m_audio->channels()));
}

void MainWindow::openMidi()
{
  if(!pxs::midi::available() || m_midi_name.isEmpty())
    return;
  QString err;
  m_midi = std::make_unique<pxs::midi::Input>();
  const bool ok = m_midi->open(m_midi_name, [this](const uint8_t* m, size_t n) {
    if(n >= 3 && ((m[0] & 0xF0) == 0x90 || (m[0] & 0xF0) == 0x80))
      m_host.midi(m[0] & 0xF0, m[1], m[2]);
  }, &err);
  if(!ok)
    statusBar()->showMessage(tr("MIDI input: %1").arg(err), 8000);
}

void MainWindow::audioSettings()
{
  QDialog dlg(this);
  dlg.setWindowTitle(tr("Audio and MIDI"));
  auto* form = new QFormLayout(&dlg);
  auto* device = new QComboBox;
  device->addItem(tr("Default output"), QByteArray{});
  for(const auto& d : QMediaDevices::audioOutputs())
    device->addItem(d.description(), d.id());
  device->setCurrentIndex(std::max(0, device->findData(m_audio_settings.device)));
  auto* rate = new QComboBox;
  rate->addItem(tr("Device's"), 0);
  for(int r : {44100, 48000, 88200, 96000, 192000})
    rate->addItem(QString("%1 Hz").arg(r), r);
  rate->setCurrentIndex(std::max(0, rate->findData(m_audio_settings.rate)));
  auto* channels = new QSpinBox;
  channels->setRange(1, 64);
  channels->setValue(m_audio_settings.channels);
  auto* buffer = new QSpinBox;
  buffer->setRange(5, 500);
  buffer->setSuffix(" ms");
  buffer->setValue(m_audio_settings.bufferMs);
  form->addRow(tr("Output device"), device);
  form->addRow(tr("Sample rate"), rate);
  form->addRow(tr("Output channels"), channels);
  form->addRow(tr("Buffer"), buffer);
  QComboBox* midi = nullptr;
  if(pxs::midi::available())
  {
    midi = new QComboBox;
    midi->addItem(tr("None"), QString{});
    for(const auto& n : pxs::midi::inputNames())
      midi->addItem(n, n);
    midi->setCurrentIndex(std::max(0, midi->findData(m_midi_name)));
    form->addRow(tr("MIDI input"), midi);
  }
  else
    form->addRow(tr("MIDI input"), new QLabel(tr("not available in this build")));
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
  form->addRow(buttons);
  if(dlg.exec() != QDialog::Accepted)
    return;

  const int before = m_audio->rate();
  m_audio_settings.device = device->currentData().toByteArray();
  m_audio_settings.rate = rate->currentData().toInt();
  m_audio_settings.channels = channels->value();
  m_audio_settings.bufferMs = buffer->value();
  m_audio_settings.save();
  startAudio();
  if(m_audio->rate() != before)
    reloadSounds(); // the sounds are read at the rate of the output
  if(midi && midi->currentData().toString() != m_midi_name)
  {
    m_midi_name = midi->currentData().toString();
    QSettings().setValue("midi/input", m_midi_name);
    m_midi.reset();
    openMidi();
  }
}

// -------------------------------------------------------------- sounds
void MainWindow::chooseFile()
{
  QStringList filters;
  for(const auto& e : SoundLoader::extensions())
    filters << "*." + e;
  const QString f = QFileDialog::getOpenFileName(this, tr("Open sound"), {},
      tr("Sounds (%1);;All files (*)").arg(filters.join(' ')));
  if(!f.isEmpty())
    loadFile(f);
}
void MainWindow::chooseFolder()
{
  const QString d = QFileDialog::getExistingDirectory(this, tr("Open folder of sounds"));
  if(!d.isEmpty())
    loadFolder(d);
}
void MainWindow::loadFile(const QString& p)
{
  statusBar()->showMessage(tr("Reading %1…").arg(p));
  m_loader.loadFile(p, m_audio->rate());
}
void MainWindow::loadFolder(const QString& d)
{
  statusBar()->showMessage(tr("Reading %1…").arg(d));
  m_loader.loadFolder(d, m_audio->rate());
}

void MainWindow::reloadSounds()
{
  if(m_lib->file)
    loadFile(QString::fromStdString(m_lib->file->path));
  if(!m_lib->folderPath.empty())
    loadFolder(QString::fromStdString(m_lib->folderPath));
}

void MainWindow::setLibrary(std::shared_ptr<Library> lib)
{
  m_lib = lib;
  m_host.setLibrary(std::make_shared<Library>(*lib));
  QSignalBlocker b(m_files);
  m_files->clear();
  for(const auto& s : lib->folder)
    m_files->addItem(QString::fromStdString(s->name));
  m_files->setCurrentIndex(int(m_host.get(FolderIndex)));
  statusBar()->showMessage(tr("Sounds ready"), 3000);
  showSound();
}

void MainWindow::showSound()
{
  std::shared_ptr<Sound> shown = m_lib->file;
  if(m_host.get(Source) > 0.5 && !m_lib->folder.empty())
  {
    int i = m_host.currentFile();
    if(i < 0 || i >= int(m_lib->folder.size()))
      i = std::clamp(int(m_host.get(FolderIndex)), 0, int(m_lib->folder.size()) - 1);
    shown = m_lib->folder[std::size_t(i)];
  }
  static std::shared_ptr<Sound> last;
  if(shown != last)
  {
    last = shown;
    m_wave->setSound(shown);
  }
}

void MainWindow::dragEnterEvent(QDragEnterEvent* e)
{
  if(e->mimeData()->hasUrls())
    e->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent* e)
{
  for(const auto& u : e->mimeData()->urls())
    if(u.isLocalFile())
    {
      openPath(u.toLocalFile());
      return;
    }
}
void MainWindow::openPath(const QString& p)
{
  const QFileInfo fi(p);
  if(fi.isDir())
  {
    if(QFileInfo::exists(QDir(p).filePath("project.json")))
      readProject(p);
    else
      loadFolder(p);
  }
  else
    loadFile(p);
}

void MainWindow::keyPressEvent(QKeyEvent* e)
{
  if(const int n = noteOfKey(e->key()); n >= 0 && !e->isAutoRepeat() && !e->modifiers())
    m_host.midi(0x90, uint8_t(n), 100);
  else
    QMainWindow::keyPressEvent(e);
}
void MainWindow::keyReleaseEvent(QKeyEvent* e)
{
  if(const int n = noteOfKey(e->key()); n >= 0 && !e->isAutoRepeat())
    m_host.midi(0x80, uint8_t(n), 0);
  else
    QMainWindow::keyReleaseEvent(e);
}

// ------------------------------------------------------------- project
void MainWindow::setProjectPath(const QString& dir)
{
  m_project = dir;
  setWindowTitle(dir.isEmpty() ? QApplication::applicationDisplayName()
                               : QString("%1 — %2").arg(QApplication::applicationDisplayName(), QFileInfo(dir).completeBaseName()));
}

void MainWindow::newProject()
{
  for(const Def& d : defs)
    set(d.id, d.def, From::Project);
  m_presets->setPresets({});
  m_lib = std::make_shared<Library>();
  setLibrary(m_lib);
  setProjectPath({});
}

void MainWindow::openProject()
{
  const QString d = QFileDialog::getExistingDirectory(this, tr("Open project"), {}, QFileDialog::ShowDirsOnly);
  if(!d.isEmpty())
    readProject(d);
}

// A project is a folder: project.json (the values by address, the presets
// with their fades), and the sounds it plays, copied in sounds/
bool MainWindow::saveProject(bool ask)
{
  QString dir = m_project;
  if(ask || dir.isEmpty())
  {
    dir = QFileDialog::getSaveFileName(this, tr("Save project"), "Krumb.krumb", tr("Krumb project (*.krumb)"));
    if(dir.isEmpty())
      return false;
    if(!dir.endsWith(".krumb"))
      dir += ".krumb";
  }
  QDir root(dir);
  if(!root.mkpath("sounds"))
  {
    QMessageBox::warning(this, "Krumb", tr("Cannot write %1").arg(dir));
    return false;
  }

  const auto copyTo = [&](const QString& from, const QString& rel) {
    const QString to = root.filePath(rel);
    if(QFileInfo(from).canonicalFilePath() == QFileInfo(to).canonicalFilePath())
      return;
    QFile::remove(to);
    QFile::copy(from, to);
  };

  QJsonObject o;
  o["version"] = 1;
  QJsonObject values;
  for(const Def& d : defs)
    values[d.address] = m_host.get(d.id);
  o["values"] = values;

  if(m_lib->file && !m_lib->file->path.empty())
  {
    const QString rel = "sounds/" + QFileInfo(QString::fromStdString(m_lib->file->path)).fileName();
    copyTo(QString::fromStdString(m_lib->file->path), rel);
    o["file"] = rel;
  }
  if(!m_lib->folder.empty())
  {
    root.mkpath("sounds/folder");
    QJsonArray files;
    for(const auto& s : m_lib->folder)
    {
      const QString rel = "sounds/folder/" + QFileInfo(QString::fromStdString(s->path)).fileName();
      copyTo(QString::fromStdString(s->path), rel);
      files.append(rel);
    }
    o["folder"] = "sounds/folder";
    o["folder_files"] = files;
  }
  QJsonArray presets;
  for(const auto& p : m_presets->presets())
    presets.append(QJsonDocument::fromJson(QByteArray::fromStdString(p.toJson())).object());
  o["presets"] = presets;

  QFile f(root.filePath("project.json"));
  if(!f.open(QIODevice::WriteOnly))
  {
    QMessageBox::warning(this, "Krumb", tr("Cannot write %1").arg(f.fileName()));
    return false;
  }
  f.write(QJsonDocument(o).toJson());
  setProjectPath(dir);
  statusBar()->showMessage(tr("Saved %1").arg(dir), 4000);
  return true;
}

void MainWindow::readProject(const QString& dir)
{
  QFile f(QDir(dir).filePath("project.json"));
  if(!f.open(QIODevice::ReadOnly))
  {
    QMessageBox::warning(this, "Krumb", tr("%1 is not a Krumb project").arg(dir));
    return;
  }
  const auto o = QJsonDocument::fromJson(f.readAll()).object();
  m_loading_project = true;
  const auto values = o["values"].toObject();
  for(const Def& d : defs)
    set(d.id, values.contains(d.address) ? values[d.address].toDouble(d.def) : d.def, From::Project);

  std::vector<pxs::core::tree::Preset> presets;
  for(const auto& v : o["presets"].toArray())
    presets.push_back(pxs::core::tree::Preset::fromJson(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact).toStdString()));
  m_presets->setPresets(presets);

  m_lib = std::make_shared<Library>();
  setLibrary(m_lib);
  const QDir root(dir);
  if(o.contains("file"))
    loadFile(root.filePath(o["file"].toString()));
  if(o.contains("folder"))
    loadFolder(root.filePath(o["folder"].toString()));
  setProjectPath(dir);
  QTimer::singleShot(1500, this, [this] { m_loading_project = false; });
}
}
