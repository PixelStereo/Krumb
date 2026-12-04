#include "mainwindow.hpp"

#include <pxs/core/tree/parameter.h>
#include <pxs/core/tree/preset.h>
#include <pxs/FoldBox.h>
#include <pxs/RangeKnob.h>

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
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMediaDevices>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSaveFile>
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
// The Deviation of a control is the spread ring of its dial, not a dial of its own
P deviationOf(P id)
{
  switch(id)
  {
    case Density: return DensityDev;
    case Position: return PositionDev;
    case Duration: return DurationDev;
    case Rate: return RateDev;
    case Gain: return GainDev;
    default: return Count;
  }
}
bool isDeviation(P id)
{
  return id == DensityDev || id == PositionDev || id == DurationDev || id == RateDev || id == GainDev;
}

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
  updateEnabled();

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
        const bool quiet = (dir == m_quiet_folder);
        if(quiet)
          m_quiet_folder.clear();
        if(!lib->folder.empty() && m_host.get(Source) < 0.5 && !quiet)
        {
          if(m_remote.active())
            m_host.set(Source, 1);
          else
            set(Source, 1, From::Panel);
        }
      });
  connect(&m_loader, &SoundLoader::failed, this, [this](const QString& m) { statusBar()->showMessage(m, 8000); });

  connect(&m_remote, &BelaRemote::opened, this, [this] { setBelaMode(true); });
  connect(&m_remote, &BelaRemote::updated, this, &MainWindow::syncRemote);
  connect(&m_remote, &BelaRemote::availabilityChanged, this, &MainWindow::syncRemote);
  connect(&m_remote, &BelaRemote::failed, this, [this](const QString& reason) {
    setBelaMode(false);
    statusBar()->showMessage(tr("Bela connection failed: %1").arg(reason), 10000);
  });

  connect(&m_timer, &QTimer::timeout, this, [this] {
    m_host.collect();
    if(m_remote.active())
      return;
    showSound();
    m_wave->sync();
    showPeak();
    m_voices->setText(tr("Voices %1 / %2").arg(m_host.headCount()).arg(int(m_host.get(MaxVoices))));
  });
  m_timer.start(33);
}

MainWindow::~MainWindow()
{
  m_midi.reset();
  m_remote.close();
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
  m_file_menu = file->menuAction();
  file->addAction(tr("New project"), QKeySequence::New, this, &MainWindow::newProject);
  file->addAction(tr("Open project…"), QKeySequence::Open, this, &MainWindow::openProject);
  file->addAction(tr("Save project"), QKeySequence::Save, this, [this] { saveProject(false); });
  file->addAction(tr("Save project as…"), QKeySequence::SaveAs, this, [this] { saveProject(true); });
  file->addSeparator();
  file->addAction(tr("Open sound file…"), this, &MainWindow::chooseFile);
  file->addAction(tr("Open folder of sounds…"), this, &MainWindow::chooseFolder);
  auto* audio = menuBar()->addMenu(tr("Audio"));
  m_audio_settings_action = audio->addAction(tr("Audio and MIDI settings…"), this, &MainWindow::audioSettings);
  auto* engine = menuBar()->addMenu(tr("Engine"));
  m_connect_bela = engine->addAction(tr("Connect to Bela…"), this, &MainWindow::connectBela);
  m_use_local = engine->addAction(tr("Use local engine"), this, [this] { setBelaMode(false); });
  m_use_local->setEnabled(false);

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
  m_open_file = openFile;
  m_open_folder = openFolder;
  srow->addWidget(openFile);
  srow->addWidget(openFolder);

  m_wave = new WaveformView(m_host);
  m_wave->setMinimumHeight(240); // room for the curves of the deviations above and below
  connect(m_wave, &WaveformView::valueEdited, this, [this](int p, double v) { set(P(p), v, From::Panel); });

  const auto addChoice = [&](QBoxLayout* into, const Def& d) {
    auto* box = new QVBoxLayout;
    auto* cap = new QLabel(d.label);
    cap->setObjectName("caption");
    auto* c = new ChoiceField(split(d.labels));
    c->setToolTip(d.help);
    c->setIndex(int(d.def));
    const P id = d.id;
    connect(c, &ChoiceField::activated, this, [this, id](int i) { set(id, i, From::Panel); });
    m_refresh[id] = [c](double v) { c->setIndex(int(v)); };
    m_widget[id] = c;
    m_caption[id] = cap;
    box->addWidget(cap);
    box->addWidget(c);
    into->addLayout(box);
  };
  const auto addKnob = [&](const Def& d, bool dial) {
    auto* k = new Knob(d.label, d.min, d.max, d.def, d.decimals, d.skew, dial, QString::fromUtf8(unitOf(d.id)));
    k->setToolTip(d.help);
    const P id = d.id;
    connect(k, &Knob::edited, this, [this, id](double v) { set(id, v, From::Panel); });
    m_refresh[id] = [k](double v) { k->setValue(v); };
    m_widget[id] = k;
    return k;
  };

  const auto addRange = [&](const Def& d, const Def& dev) {
    auto* k = new pxs::RangeKnob(d.label);
    k->setRange(d.min, d.max);
    k->setSkew(d.skew);
    k->setDecimals(d.decimals);
    k->setSuffix(QString::fromUtf8(unitOf(d.id)));
    k->setDefault(d.def);
    k->setValue(d.def);
    k->setSpreadEnabled(true);
    k->setSpread(dev.def);
    k->setToolTip(QStringLiteral("%1\n%2 (Alt + drag the dial)").arg(d.help, dev.help));
    const P id = d.id, did = dev.id;
    connect(k, &pxs::RangeKnob::valueEdited, this, [this, id](double v) { set(id, v, From::Panel); });
    connect(k, &pxs::RangeKnob::spreadEdited, this, [this, did](double v) { set(did, v, From::Panel); });
    m_refresh[id] = [k](double v) { k->setValue(v); };
    m_refresh[did] = [k](double v) { k->setSpread(v); };
    m_widget[id] = m_widget[did] = k;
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
    m_widget[FolderIndex] = m_files;
    m_caption[FolderIndex] = cap;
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
  auto* presetsButton = new QPushButton(tr("Presets"));
  m_preset_button = presetsButton;
  presetsButton->setProperty("role", "chip");
  presetsButton->setCheckable(true);
  presetsButton->setToolTip(tr("Show or hide the library of presets"));
  srow->addWidget(presetsButton, 0, Qt::AlignBottom);
  root->addWidget(sound);
  root->addWidget(m_wave, 1);

  // The five panels
  auto* sections = new QHBoxLayout;
  root->addLayout(sections);
  const char* order[] = {"Play", "Grain", "Pitch", "Output", "Window"};
  for(const char* name : order)
  {
    auto* box = new pxs::FoldBox(name); // a click on its title folds it away
    box->setObjectName("section");
    if(QString(name) == "Window")
      box->setMinimumWidth(170);
    auto* grid = new QGridLayout(box);
    grid->setSpacing(2);
    int col = 0, row = 0, extra = 100;
    for(const Def& d : defs)
    {
      if(QString(d.section) != name || (d.id == WinX || d.id == WinY) || isDeviation(d.id))
        continue;
      const P id = d.id;
      if(d.kind == Kind::Float || d.kind == Kind::Int)
      {
        const P dev = deviationOf(d.id);
        grid->addWidget(dev != Count ? static_cast<QWidget*>(addRange(d, defs[dev])) : addKnob(d, d.kind == Kind::Float), row, col, Qt::AlignTop);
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
        m_widget[id] = c;
        grid->addWidget(c, extra++, 0, 1, 3);
      }
      else
      {
        auto* c = new ChoiceField(split(d.labels));
        c->setToolTip(d.help);
        c->setIndex(int(d.def));
        connect(c, &ChoiceField::activated, this, [this, id](int i) { set(id, i, From::Panel); });
        m_refresh[id] = [c](double v) { c->setIndex(int(v)); };
        auto* cap = new QLabel(d.label);
        cap->setObjectName("caption");
        m_widget[id] = c;
        m_caption[id] = cap;
        grid->addWidget(cap, extra++, 0, 1, 3);
        grid->addWidget(c, extra++, 0, 1, 3);
      }
    }
    if(QString(name) == "Play")
    {
      auto* trig = new QPushButton(tr("Trigger"));
      trig->setToolTip(tr("Plays one grain each time it is pressed"));
      connect(trig, &QPushButton::pressed, this, &MainWindow::trigger);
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
    sections->addWidget(box, name == QString("Window") ? 0 : 1, Qt::AlignTop);
  }

  m_status = new QLabel;
  m_osc_status = new QLabel;
  m_meter = new LevelMeter;
  m_meter->setToolTip(tr("Output level, -60 dB to full scale; the end goes red when it went past and was cut"));
  statusBar()->addWidget(m_status, 1);

  // The bottom bar: a keyboard to play with, how many voices, the level
  auto* bar = new QHBoxLayout;
  m_keys = new KeyboardStrip;
  m_keys->setToolTip(tr("Click, or use the computer's keys: A W S E D F T G Y H U J K"));
  connect(m_keys, &KeyboardStrip::pressed, this, [this](int n) { note(n, 100); });
  connect(m_keys, &KeyboardStrip::released, this, [this](int n) { note(n, 0); });
  m_voices = new QLabel;
  m_voices->setObjectName("caption");
  bar->addWidget(m_keys);
  bar->addStretch();
  bar->addWidget(m_voices);
  bar->addWidget(m_meter);
  root->addLayout(bar);
  statusBar()->addPermanentWidget(m_osc_status);

  // The presets: pxs's library, with its fade time in seconds, over the tree
  m_presets = new pxs::presetview::PresetView(m_tree);
  auto* dock = new QDockWidget(tr("Presets"));
  dock->setWidget(m_presets);
  dock->setObjectName("presets");
  addDockWidget(Qt::RightDockWidgetArea, dock);
  dock->hide(); // the library is there from View or the Presets button, the sound and its controls have the room
  connect(presetsButton, &QPushButton::toggled, dock, &QDockWidget::setVisible);
  connect(dock, &QDockWidget::visibilityChanged, presetsButton, &QPushButton::setChecked);
  m_preset_action = dock->toggleViewAction();
  menuBar()->addMenu(tr("View"))->addAction(m_preset_action);

  new QShortcut(Qt::Key_Space, this, [this] {
    set(Continuous, value(Continuous) > 0.5 ? 0. : 1., From::Panel);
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
          const double v = value(id);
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
    trigger();
    return true;
  }, "Plays one grain");
  // /krumb/midi/note <note> <velocity>: velocity 0 is a note off
  m_tree.addAction("/krumb/midi/note", "ii", [this](const pxs::core::ValueList& a) {
    if(a.size() < 2)
      return false;
    const auto pitch = a[0].number(), velocity = a[1].number();
    if(!pitch || !velocity || !std::isfinite(*pitch) || !std::isfinite(*velocity))
      return false;
    note(int(std::clamp(*pitch, 0., 127.)), int(std::clamp(*velocity, 0., 127.)));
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
  if(m_remote.active())
  {
    const bool sent = m_remote.set(id, value);
    if(m_refresh[id])
      m_refresh[id](m_remote.value(id));
    if(!sent)
      return;
  }
  else
    m_host.set(id, value);
  if(!m_remote.active() && (from != From::Panel || id == Position || id == SampleStart || id == SampleEnd || id == Duration))
    if(m_refresh[id])
      m_refresh[id](value);
  if(from != From::Osc)
    m_tree.changed(path(d).toStdString());
  if(id == WinMode || id == WinX || id == WinY)
    m_window->set(int(this->value(WinMode)), this->value(WinX), this->value(WinY));
  if(!m_remote.active() && (id == Source || id == FolderIndex))
    showSound();
  updateEnabled();
}

void MainWindow::connectBela()
{
  QSettings settings;
  bool accepted = false;
  const auto address = QInputDialog::getText(this, tr("Connect to Bela"),
      tr("OSCQuery host or URL"), QLineEdit::Normal,
      settings.value("bela/endpoint", "http://bela.local:9001").toString(), &accepted).trimmed();
  if(!accepted || address.isEmpty())
    return;
  QUrl endpoint{address.contains("://") ? address : QStringLiteral("http://") + address};
  if(endpoint.port() == -1)
    endpoint.setPort(9001);
  if(!endpoint.isValid() || endpoint.scheme() != "http" || endpoint.host().isEmpty()
     || endpoint.port() <= 0 || !endpoint.userInfo().isEmpty()
     || (!endpoint.path().isEmpty() && endpoint.path() != "/") || endpoint.hasQuery() || endpoint.hasFragment())
  {
    QMessageBox::warning(this, tr("Connect to Bela"), tr("Enter an OSCQuery URL such as http://bela.local:9001."));
    return;
  }
  settings.setValue("bela/endpoint", endpoint.toString());
  m_connect_bela->setEnabled(false);
  m_use_local->setEnabled(true);
  statusBar()->showMessage(tr("Connecting to %1…").arg(endpoint.host()));
  m_remote.open(endpoint);
}

void MainWindow::setBelaMode(bool active)
{
  statusBar()->clearMessage();
  if(active)
  {
    m_forward_midi.store(true);
    for(int key = 0; key < 128; ++key)
      m_host.midi(0x80, uint8_t(key), 0);
    m_audio->stop();
    m_preset_button->setChecked(false);
  }
  else
  {
    const bool resume = m_remote.active();
    m_remote.close();
    m_forward_midi.store(false);
    if(resume)
      startAudio();
  }
  for(int key = 0; key < 128; ++key)
    m_keys->setHeld(key, false);

  m_connect_bela->setEnabled(!active);
  m_use_local->setEnabled(active);
  m_file_menu->setEnabled(!active);
  m_audio_settings_action->setEnabled(!active);
  m_preset_action->setEnabled(!active);
  for(auto* button : {m_open_file, m_open_folder, m_preset_button})
    button->setVisible(!active);
  m_wave->setVisible(!active);
  m_meter->setVisible(!active);
  m_voices->setVisible(!active);
  setAcceptDrops(!active);
  refreshSoundList();
  syncRemote();
  if(!active)
    showSound();
}

void MainWindow::refreshSoundList()
{
  QSignalBlocker blocker(m_files);
  m_files->clear();
  if(m_remote.active())
  {
    for(int i = 0; i < m_remote.folderSize(); ++i)
      m_files->addItem(tr("Sound %1").arg(i + 1));
  }
  else
  {
    for(const auto& sound : m_lib->folder)
      m_files->addItem(QString::fromStdString(sound->name));
  }
  m_files->setCurrentIndex(int(value(FolderIndex)));
}

void MainWindow::syncRemote()
{
  if(m_remote.active())
  {
    m_status->setText(m_remote.online() ? tr("Bela remote") : tr("Bela remote · waiting for connection"));
    if(m_files->count() != m_remote.folderSize())
      refreshSoundList();
  }
  for(const auto& d : defs)
    if(m_refresh[d.id])
      m_refresh[d.id](value(d.id));
  m_window->set(int(value(WinMode)), value(WinX), value(WinY));
  updateEnabled();
}

double MainWindow::value(P id) const
{
  return m_remote.active() ? m_remote.value(id) : m_host.get(id);
}

void MainWindow::trigger()
{
  if(m_remote.active())
    m_remote.trigger();
  else
    m_host.trigger();
}

// --------------------------------------------------------------- audio
// A control that changes nothing in the state the others are in is greyed: the
// ones for a folder with one file, Time under Region, Quantize mode with no grid…
void MainWindow::updateEnabled()
{
  const auto v = [&](P p) { return value(p); };
  const auto on = [&](P p, bool enabled) {
    enabled = enabled && (!m_remote.active() || m_remote.writable(p));
    if(m_widget[p])
      m_widget[p]->setEnabled(enabled);
    if(m_caption[p])
      m_caption[p]->setEnabled(enabled);
  };
  for(const auto& def : defs)
    if(!isDeviation(def.id))
      on(def.id, true);
  m_window->setEnabled(!m_remote.active() || m_remote.online());
  const bool folder = v(Source) > 0.5;
  on(FolderIndex, folder);
  on(SoundOrder, folder);
  on(ScanFolder, folder);
  const bool sound = m_remote.active() || (m_lib && (m_lib->file || !m_lib->folder.empty()));
  on(SrcChannels, sound);
  on(ChannelOffset, sound);

  const bool midi = v(OnMidi) > 0.5;
  const bool byNote = folder && int(v(SoundOrder)) == 6;
  const bool places = int(v(OnMidi)) == 4 || int(v(OnMidi)) == 5; // Set position, Trigger and set position
  on(Velocity, midi);
  on(LowNote, midi || byNote);
  on(HighNote, midi || byNote);

  const int grid = int(v(Quantize));
  on(QuantizeMode, grid > 0);
  on(Tempo, grid >= 1 && grid <= 10); // notes and bars follow the tempo, seconds do not

  const bool time = int(v(DurationMode)) == 1;
  on(Duration, !time);
  on(DurationTime, time);
  on(ScanMode, v(Scan) != 0. || places);
  on(RateSemitones, v(RateDev) > 0.);
}

void MainWindow::showPeak()
{
  const float p = m_host.takePeak();
  // Falls by a quarter of a second's worth of decibels at each tick, jumps up at once
  m_peak_hold = std::max(p, m_peak_hold * 0.93f);
  if(p > 1.f)
    m_clip_ticks = 45; // CLIP stays for a second and a half
  else if(m_clip_ticks > 0)
    m_clip_ticks--;
  m_peak_top = std::max(p, m_peak_top * 0.985f); // the marker stays a little longer than the bar
  m_meter->setLevel(std::min(m_peak_hold, 1.f), std::min(m_peak_top, 1.f), m_clip_ticks > 0);
}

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
    {
      const int key = m[1], vel = (m[0] & 0xF0) == 0x90 ? m[2] : 0;
      if(m_forward_midi.load())
        QMetaObject::invokeMethod(this, [this, key, vel] {
          if(m_remote.active())
            note(key, vel);
        }, Qt::QueuedConnection);
      else
      {
        m_host.midi(m[0] & 0xF0, m[1], m[2]);
        QMetaObject::invokeMethod(m_keys, [this, key, vel] { m_keys->setHeld(key, vel > 0); }, Qt::QueuedConnection);
      }
    }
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
void MainWindow::loadFolder(const QString& d, bool select)
{
  if(!select)
    m_quiet_folder = d;
  statusBar()->showMessage(tr("Reading %1…").arg(d));
  m_loader.loadFolder(d, m_audio->rate());
}

void MainWindow::reloadSounds()
{
  if(m_lib->file)
    loadFile(QString::fromStdString(m_lib->file->path));
  if(!m_lib->folderPath.empty())
    loadFolder(QString::fromStdString(m_lib->folderPath), false);
}

void MainWindow::setLibrary(std::shared_ptr<Library> lib)
{
  m_lib = lib;
  m_host.setLibrary(std::make_shared<Library>(*lib));
  if(m_remote.active())
    return;
  refreshSoundList();
  statusBar()->showMessage(tr("Sounds ready"), 3000);
  showSound();
  updateEnabled();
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
  if(shown != m_shown)
  {
    m_shown = shown;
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
  if(m_remote.active())
    return;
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

void MainWindow::note(int n, int velocity)
{
  if(m_remote.active())
    m_remote.note(n, velocity);
  else
    m_host.midi(velocity > 0 ? 0x90 : 0x80, uint8_t(n), uint8_t(velocity));
  m_keys->setHeld(n, velocity > 0);
}

void MainWindow::keyPressEvent(QKeyEvent* e)
{
  if(const int n = noteOfKey(e->key()); n >= 0 && !e->isAutoRepeat() && !e->modifiers())
    note(n, 100);
  else
    QMainWindow::keyPressEvent(e);
}
void MainWindow::keyReleaseEvent(QKeyEvent* e)
{
  if(const int n = noteOfKey(e->key()); n >= 0 && !e->isAutoRepeat())
    note(n, 0);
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
namespace
{
constexpr int project_version = 1;

// Copies a sound into the project unless the copy there is as big and as new
// as it is; false when it could not
bool copySound(const QString& from, const QString& to)
{
  const QFileInfo src(from), dst(to);
  if(src.canonicalFilePath() == dst.canonicalFilePath())
    return true;
  if(dst.exists() && dst.size() == src.size() && dst.lastModified() >= src.lastModified())
    return true;
  // Copied beside, then renamed: a copy that stops halfway never replaces a whole one
  const QString part = to + ".part";
  QFile::remove(part);
  if(!QFile::copy(from, part))
    return false;
  QFile::remove(to);
  return QFile::rename(part, to);
}
}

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

  QStringList failed;
  const auto copyTo = [&](const QString& from, const QString& rel) {
    if(!copySound(from, root.filePath(rel)))
      failed << from;
  };

  QJsonObject o;
  o["version"] = project_version;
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
  if(!failed.isEmpty())
  {
    QMessageBox::warning(this, "Krumb",
        tr("Not saved: %n sound(s) could not be copied (is the disk full?)\n%1", nullptr, int(failed.size()))
            .arg(failed.join('\n')));
    return false;
  }
  QJsonArray presets;
  for(const auto& p : m_presets->presets())
    presets.append(QJsonDocument::fromJson(QByteArray::fromStdString(p.toJson())).object());
  o["presets"] = presets;

  // All of project.json or the one there before, never half of it
  QSaveFile f(root.filePath("project.json"));
  if(!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(o).toJson()) < 0 || !f.commit())
  {
    QMessageBox::warning(this, "Krumb", tr("Cannot write %1").arg(f.fileName()));
    return false;
  }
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
  QJsonParseError parse;
  const auto doc = QJsonDocument::fromJson(f.readAll(), &parse);
  if(parse.error != QJsonParseError::NoError || !doc.isObject())
  {
    QMessageBox::warning(this, "Krumb", tr("%1 cannot be read: %2").arg(dir, parse.errorString()));
    return;
  }
  const auto o = doc.object();
  if(o["version"].toInt() != project_version)
  {
    QMessageBox::warning(this, "Krumb",
        tr("%1 was saved as version %2 of the project format; this Krumb reads version %3")
            .arg(dir).arg(o["version"].toInt()).arg(project_version));
    return;
  }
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
  // The Source the project saved stays, whenever the folder is read
  if(o.contains("folder"))
    loadFolder(root.filePath(o["folder"].toString()), false);
  setProjectPath(dir);
}
}
