#include "mainwindow.hpp"

#include "logo.hpp"
#include "fxpanel.hpp"

#include <pxs/Convert.h>
#include <pxs/core/tree/parameter.h>
#include <pxs/core/tree/preset.h>
#include <pxs/RangeKnob.h>
#include <pxs/Theme.h>
#include <SliderField.h>
#include <pxs/FilterEditor.h>

#include <QAction>
#include <QApplication>
#include <QSettings>
#include <QSet>
#include <QFileInfo>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QPainter>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QTreeWidget>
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
#include <QProgressBar>
#include <QUuid>
#include <QUrl>
#include <limits>
#ifdef Q_OS_MACOS
#include "microphone_mac.hpp"
#include <QDesktopServices>
#include <QPointer>
#endif
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QScreen>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QListWidget>
#include <QMutex>
#include <QMutexLocker>
#include <QToolTip>
#include <QKeyEvent>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

namespace app
{
namespace
{
QStringList split(const char* s) { return s ? QString(s).split(',') : QStringList{}; }
QString path(const Def& d) { return QStringLiteral("/") + d.address; }

// A named object keeps its address when its position in an array changes.
void visitFields(const QJsonValue& value, const QStringList& route,
                 const std::function<void(const QStringList&, const QJsonValue&)>& visit)
{
  if(value.isObject())
  {
    const auto object = value.toObject();
    for(auto field = object.begin(); field != object.end(); ++field)
      if(field.key() != "id")
        visitFields(field.value(), route + QStringList{field.key()}, visit);
  }
  else if(value.isArray())
  {
    const auto array = value.toArray();
    for(qsizetype i = 0; i < array.size(); ++i)
    {
      const auto item = array.at(i);
      const auto id = item.toObject().value("id").toString();
      visitFields(item, route + QStringList{id.isEmpty() ? QString::number(i) : "@" + id}, visit);
    }
  }
  else if(value.isBool() || value.isString() || value.isDouble())
    visit(route, value);
}

qsizetype fieldIndex(const QJsonArray& array, const QString& segment)
{
  if(segment.startsWith('@'))
  {
    for(qsizetype i = 0; i < array.size(); ++i)
      if(array.at(i).toObject().value("id").toString() == segment.mid(1))
        return i;
    return -1;
  }
  bool ok = false;
  const auto i = segment.toLongLong(&ok);
  return ok && i >= 0 && i < array.size() ? i : -1;
}

QJsonValue fieldValue(const QJsonValue& value, const QStringList& route, qsizetype depth = 0)
{
  if(depth == route.size())
    return value;
  const auto& segment = route.at(depth);
  if(value.isObject())
    return fieldValue(value.toObject().value(segment), route, depth + 1);
  if(value.isArray())
  {
    const auto array = value.toArray();
    const auto index = fieldIndex(array, segment);
    if(index >= 0)
      return fieldValue(array.at(index), route, depth + 1);
  }
  return {};
}

QJsonValue replaceField(const QJsonValue& value, const QStringList& route,
                        const QJsonValue& replacement, qsizetype depth = 0)
{
  if(depth == route.size())
    return replacement;
  const auto& segment = route.at(depth);
  if(value.isObject())
  {
    auto object = value.toObject();
    if(object.contains(segment))
      object[segment] = replaceField(object.value(segment), route, replacement, depth + 1);
    return object;
  }
  if(value.isArray())
  {
    auto array = value.toArray();
    const auto index = fieldIndex(array, segment);
    if(index >= 0)
      array.replace(index, replaceField(array.at(index), route, replacement, depth + 1));
    return array;
  }
  return value;
}

std::string fieldAddress(std::string prefix, const QStringList& route)
{
  for(const auto& segment : route)
    prefix += "/" + QUrl::toPercentEncoding(segment.startsWith('@') ? segment.mid(1) : segment).toStdString();
  return prefix;
}

QJsonObject snapshotState(const std::string& value)
{
  const auto args = QJsonDocument::fromJson(QByteArray::fromStdString(value)).array();
  return args.isEmpty() ? QJsonObject{} : QJsonDocument::fromJson(args.at(0).toString().toUtf8()).object();
}

bool isDeviation(P id)
{
  return std::any_of(std::begin(defs), std::end(defs), [id](const Def& d) { return deviationOf(d.id) == id; });
}

// The computer keyboard as a piano, starting at C4.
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
  connect(m_osc.get(), &pxs::OscService::messageReceived, this, [this](const osc::Message& message, int accepted) {
    if(accepted == 0 && message.address.startsWith(QStringLiteral("/krumb/")))
    {
      auto legacy = pxs::convert::toCore(message);
      legacy.address.erase(0, 6);
      m_tree.apply(legacy);
    }
  });
  m_map = std::make_unique<MidiMap>(MidiMap::Io{
      [this](P id) { return value(id); },
      [this](P id, double v) { set(id, v, From::Mapping); },
      [this] { trigger(); }});

  build();
  declare();
  updateEnabled();

  m_audio_settings.load();
  m_midi_name = QSettings().value("midi/input").toString();
  startAudio();
  setLibrary(m_lib);
  openMidi();

  if(m_osc->start(0, 0))
    m_osc_status->setText(tr("OSC %1 · OSCQuery %2").arg(m_osc->oscPort()).arg(m_osc->httpPort()));

  connect(&m_input, &AudioInput::interrupted, this, [this] {
    const auto error = m_input.error();
    armInput(false);
    statusBar()->showMessage(error, 8000);
  });
  auto* devices = new QMediaDevices(this);
  connect(devices, &QMediaDevices::audioInputsChanged, this, [this] {
    if(!m_input.active())
      return;
    const auto inputs = QMediaDevices::audioInputs();
    if(std::none_of(inputs.begin(), inputs.end(), [this](const auto& device) {
         return device.id() == m_input.deviceId();
       }))
    {
      armInput(false);
      statusBar()->showMessage(tr("Audio input disconnected."), 8000);
    }
  });
  connect(&m_input, &AudioInput::recordLimit, this, [this] {
    finishCapture();
    statusBar()->showMessage(tr("Recording limit reached. The captured take is ready."), 8000);
  });
  connect(&m_loader, &SoundLoader::progress, this, [this](const QString& file, double part) {
    if(m_file_loading || m_folder_loading)
      m_wave->setLoading(tr("Loading %1… %2 %").arg(file).arg(int(part * 100)), part);
  });
  connect(&m_loader, &SoundLoader::fileFailed, this, [this] {
    m_file_loading = false;
    updateMediaStatus();
  });
  connect(&m_loader, &SoundLoader::fileLoaded, this, [this](std::shared_ptr<Sound> s, bool select) {
    m_file_loading = false;
    m_missing_file.clear();
    updateMediaStatus();
    auto lib = std::make_shared<Library>(*m_lib);
    lib->file = std::move(s);
    setLibrary(lib);
    if(select && !m_remote.active())
    {
      set(Source, FileSource, From::Project);
      grainsByTime(m_lib->file->seconds());
    }
  });
  connect(&m_loader, &SoundLoader::folderLoaded, this,
      [this](QString dir, std::vector<std::shared_ptr<Sound>> sounds,
             QStringList paths, QStringList unavailable, bool select) {
        m_folder_loading = false;
        m_folder_paths = std::move(paths);
        m_unavailable_folder_paths = std::move(unavailable);
        if(!m_folder_paths.isEmpty() || QDir(dir).exists())
          m_missing_folder.clear();
        updateMediaStatus();
        auto lib = std::make_shared<Library>(*m_lib);
        lib->folderPath = dir.toStdString();
        lib->folder = std::move(sounds);
        lib->generation++;
        setLibrary(lib);
        if(!lib->folder.empty() && select)
        {
          if(m_remote.active())
            m_host.set(Source, 1);
          else
          {
            set(Source, FolderSource, From::Project);
            double longest = 0.;
            for(const auto& sound : lib->folder)
              longest = std::max(longest, sound->seconds());
            grainsByTime(longest);
          }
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
    const double elapsed = double(m_tick.restart()) / 1000.;
    m_map->tick(std::min(0.1, elapsed));
    m_preset_playback.advance(m_tree, elapsed);
    if(m_map_selected && m_map_chip->isChecked())
    {
      InteractionTelemetry t;
      if(m_map->telemetry(m_map_selected, &t))
        m_filters->setTrace(true, t.input, t.stages);
    }
    if(!m_file_loading && !m_folder_loading)
      m_wave->setLoading({});
    if(m_remote.active())
      return;
    showSound();
    showPeak();
    updateCapture();
    m_voices->setText(tr("VOICES  %1 / %2").arg(m_host.headCount()).arg(int(m_host.get(MaxVoices))));
  });
  m_tick.start();
  qApp->installEventFilter(this);
  m_timer.start(33);
  auto* animation = new QTimer(this);
  animation->setTimerType(Qt::PreciseTimer);
  connect(animation, &QTimer::timeout, m_wave, [this] {
    if(m_wave->isVisible())
      m_wave->sync();
  });
  animation->start(16);
}

MainWindow::~MainWindow()
{
  qApp->removeEventFilter(this);
  m_map->setWanted(false);
  m_remote.close();
  m_osc->stop();
  m_audio->stop();
}

void MainWindow::closeEvent(QCloseEvent* e)
{
  releaseComputerKeys();
  m_input.stop();
  setDrawerOpen(0, false);
  QSettings().setValue("midi/input", m_midi_name);
  e->accept();
}

// ------------------------------------------------------------------ UI
namespace
{
// The width of a cell of controls
constexpr int cell_w = 80;
constexpr int field_h = 26;
constexpr int dial_px = 44;
constexpr int drawer_w = 356;

class ControlDial final : public pxs::RangeKnob
{
public:
  ControlDial(const app::Def& d, bool withSpread)
      : pxs::RangeKnob(d.label)
  {
    setRange(d.min, d.max);
    setSkew(d.skew);
    setDecimals(d.decimals);
    setSuffix(QString::fromUtf8(unitOf(d.id)));
    setDefault(d.def);
    setValue(d.def);
    setDialSize(dial_px);
    setSpreadEnabled(withSpread);

    // Keep the number fields centred on the dial, including while editing.
    const auto fields = findChildren<SliderField*>(Qt::FindDirectChildrenOnly);
    for(auto* field : fields)
    {
      field->setCompact(true);
      field->findChild<QDoubleSpinBox*>()->setAlignment(Qt::AlignCenter);
    }
    if(withSpread)
    {
      m_spreadField = fields.last();
      auto* spin = m_spreadField->findChild<QDoubleSpinBox*>();
      const auto label = d.id == app::Gain ? tr("Gain deviation") : tr("Spread");
      spin->setPrefix((d.id == app::Gain ? tr("Deviation") : label) + QLatin1Char(' '));
      spin->setObjectName("spreadValue");
      spin->setAccessibleName(label);
      const auto longest = spin->prefix() + QString::number(spin->maximum()) + spin->suffix();
      m_spreadField->setFixedWidth(std::max(88, spin->fontMetrics().horizontalAdvance(longest) + 16));
    }
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setMinimumHeight(sizeHint().height());
  }

  bool isSpreadField(const QWidget* widget) const
  {
    return m_spreadField && (widget == m_spreadField || m_spreadField->isAncestorOf(widget));
  }

  QSize sizeHint() const override { return layout()->sizeHint(); }

private:
  SliderField* m_spreadField{};
};

QFrame* frame(const char* name)
{
  auto* f = new QFrame;
  f->setObjectName(name);
  return f;
}
QFrame* separator()
{
  auto* f = new QFrame;
  f->setObjectName("sep");
  f->setFixedWidth(1);
  f->setFixedHeight(22);
  return f;
}
}

void MainWindow::build()
{
  auto* file = menuBar()->addMenu(tr("File"));
  m_file_menu = file->menuAction();
  file->addAction(tr("New project"), QKeySequence::New, this, &MainWindow::newProject);
  file->addAction(tr("Open project…"), QKeySequence::Open, this, &MainWindow::openProject);
  file->addAction(tr("Save project"), QKeySequence::Save, this, [this] { saveProject(false); });
  file->addAction(tr("Save project as…"), QKeySequence::SaveAs, this, [this] { saveProject(true); });
  file->addAction(tr("Collect Files…"), this, [this] { saveProject(true, true); });
  m_relink_media = file->addAction(tr("Relink Missing Media…"), this, &MainWindow::relinkMissing);
  m_relink_media->setEnabled(false);
  file->addSeparator();
  file->addAction(tr("Open sound file…"), this, &MainWindow::chooseFile);
  file->addAction(tr("Open folder of sounds…"), this, &MainWindow::chooseFolder);
  m_export_capture = file->addAction(tr("Export capture as WAV…"), this, &MainWindow::exportCapture);
  m_export_capture->setEnabled(false);
  auto* audio = menuBar()->addMenu(tr("Audio"));
  auto* settings = audio->addAction(tr("Settings…"), this, &MainWindow::applicationSettings);
  settings->setMenuRole(QAction::PreferencesRole);
  settings->setShortcut(QKeySequence::Preferences);
  m_arm_input_action = audio->addAction(tr("Arm audio input"));
  m_arm_input_action->setCheckable(true);
  connect(m_arm_input_action, &QAction::triggered, this, &MainWindow::armInput);
  auto* engine = menuBar()->addMenu(tr("Engine"));
  m_connect_bela = engine->addAction(tr("Connect to Bela…"), this, &MainWindow::connectBela);
  m_use_local = engine->addAction(tr("Use local engine"), this, [this] { setBelaMode(false); });
  m_use_local->setEnabled(false);

  auto* central = new QWidget;
  m_content = new QGridLayout(central);
  m_content->setContentsMargins(0, 0, 0, 0);
  m_content->setSpacing(0);
  m_content->setColumnStretch(0, 1);
  m_controls = new QWidget(central);
  m_content->addWidget(m_controls, 0, 0);
  auto* root = new QVBoxLayout(m_controls);
  root->setContentsMargins(6, 6, 6, 6);
  root->setSpacing(5);
  auto* sections = new QSplitter(Qt::Vertical);
  sections->setHandleWidth(5);
  sections->setChildrenCollapsible(false);
  sections->addWidget(central);
  setCentralWidget(sections);

  m_wave = new WaveformView(m_host);
  m_wave->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  connect(m_wave, &WaveformView::valueEdited, this, [this](int p, double v) { set(P(p), v, From::Panel); });

  // A caption over a widget, the caption being what updateEnabled greys with it
  const auto captioned = [&](QWidget* w, const QString& text, P id, Qt::Alignment align = Qt::AlignLeft) {
    auto* box = new QWidget;
    auto* l = new QVBoxLayout(box);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(2);
    auto* cap = new QLabel(text);
    cap->setObjectName("caption");
    cap->setAlignment(align);
    cap->setCursor(Qt::PointingHandCursor);
    cap->setToolTip(tr("Click to go back to the default value"));
    l->addWidget(cap);
    l->addWidget(w, 0, align);
    m_caption[id] = cap;
    return box;
  };
  const auto addChoice = [&](const Def& d) {
    auto* c = new ChoiceField(split(d.labels));
    c->setToolTip(d.help);
    c->setIndex(int(d.def));
    c->setFixedHeight(field_h);
    const P id = d.id;
    connect(c, &ChoiceField::activated, this, [this, id](int i) { set(id, i, From::Panel); });
    m_refresh[id] = [c](double v) { c->setIndex(int(v)); };
    m_widget[id] = c;
    return c;
  };
  // A whole number is a readout; a float is a dial, the same one with or without its spread
  const auto addNumber = [&](const Def& d, bool compact) {
    auto* k = new NumberBox(d.min, d.max, d.def, compact);
    k->setToolTip(d.help);
    const P id = d.id;
    connect(k, &NumberBox::edited, this, [this, id](double v) { set(id, v, From::Panel); });
    m_refresh[id] = [k](double v) { k->setValue(v); };
    m_widget[id] = k;
    return k;
  };
  const auto addRange = [&](const Def& d, const Def* dev) {
    auto* k = new ControlDial(d, dev != nullptr);
    if(auto* cap = k->findChild<QLabel*>())
    {
      cap->setCursor(Qt::PointingHandCursor);
      cap->setToolTip(tr("Click to go back to the default value"));
    }
    const P id = d.id;
    connect(k, &pxs::RangeKnob::valueEdited, this, [this, id](double v) { set(id, v, From::Panel); });
    m_refresh[id] = [k](double v) { k->setValue(v); };
    m_widget[id] = k;
    if(dev)
    {
      k->setSpread(dev->def);
      k->setToolTip(QStringLiteral("%1\n%2 (Alt + drag the dial)").arg(d.help, dev->help));
      const P did = dev->id;
      connect(k, &pxs::RangeKnob::spreadEdited, this, [this, did](double v) { set(did, v, From::Panel); });
      m_refresh[did] = [k](double v) { k->setSpread(v); };
    }
    else
      k->setToolTip(d.help);
    return k;
  };
  // ---- The row over the waveform: the mark, the presets, MIDI, where the sound comes from
  auto* top = frame("topbar");
  auto* srow = new QHBoxLayout(top);
  srow->setContentsMargins(7, 4, 7, 4);
  srow->setSpacing(6);
  auto* mark = new QLabel;
  {
    const qreal dpr = devicePixelRatioF();
    QPixmap px(QSize(46, 28) * dpr);
    px.setDevicePixelRatio(dpr);
    px.fill(Qt::transparent);
    QPainter p(&px);
    paintLogo(p, QRectF(0, 0, 46, 28));
    mark->setPixmap(px);
  }
  srow->addWidget(mark);
  srow->addWidget(separator());

  m_presets = new pxs::presetview::PresetView(m_tree, nullptr, this);
  m_presets->setRecaller([this](int index) { return recallPreset(index); });
  m_presets->setDefaultFade(std::clamp(QSettings().value("presets/defaultFade", 1.).toDouble(), 0., 3600.));
  std::vector<pxs::presetview::CustomScope> customScopes;
  const auto savedScopes = QJsonDocument::fromJson(QSettings().value("presets/customScopes").toByteArray()).array();
  for(const auto item : savedScopes)
  {
    const auto scope = item.toObject();
    pxs::presetview::CustomScope saved{scope.value("id").toString(), scope.value("name").toString(), {}};
    for(const auto path : scope.value("paths").toArray())
      saved.paths.append(path.toString());
    if(!saved.id.isEmpty() && !saved.name.isEmpty())
      customScopes.push_back(std::move(saved));
  }
  m_presets->setCustomScopes(std::move(customScopes));
  connect(m_presets, &pxs::presetview::PresetView::customScopesChanged, this, [this] {
    QJsonArray scopes;
    for(const auto& scope : m_presets->customScopes())
      scopes.append(QJsonObject{{"id", scope.id}, {"name", scope.name}, {"paths", QJsonArray::fromStringList(scope.paths)}});
    QSettings().setValue("presets/customScopes", QJsonDocument(scopes).toJson(QJsonDocument::Compact));
  });
  if(auto* fields = m_presets->inspector()->findChild<QTreeWidget*>())
  {
    fields->header()->resizeSection(0, 250);
    fields->header()->setSectionResizeMode(1, QHeaderView::Stretch);
  }
  m_presets->setMinimumHeight(300);
  m_presets->setMaximumHeight(600);
  sections->addWidget(m_presets);
  sections->handle(1)->setEnabled(false);
  sections->setStretchFactor(0, 0);
  sections->setStretchFactor(1, 1);
  m_presets->hide();
  m_preset_button = new QToolButton;
  m_preset_button->setText(tr("Presets"));
  m_preset_button->setPopupMode(QToolButton::InstantPopup);
  m_preset_button->setFixedHeight(field_h);
  m_preset_button->setFont(QApplication::font());
  m_preset_button->setFixedWidth(112);
  m_preset_button->setToolTip(tr("Recall a preset, update the one that is current, or keep the sound as a new one"));
  m_preset_menu = new QMenu(m_preset_button);
  m_preset_button->setMenu(m_preset_menu);
  connect(m_preset_menu, &QMenu::aboutToShow, this, &MainWindow::fillPresetMenu);
  connect(m_presets, &pxs::presetview::PresetView::presetRecalled, this, [this](int, const QString& name) {
    const int room = m_preset_button->width() - 18;
    m_preset_button->setText(m_preset_button->fontMetrics().elidedText(name, Qt::ElideRight, room));
  });
  srow->addWidget(m_preset_button);

  m_learn = new QPushButton(tr("MIDI learn"));
  m_learn->setObjectName("learn");
  m_learn->setCheckable(true);
  m_learn->setFixedHeight(field_h);
  m_learn->setToolTip(tr("Click, then click a control, then move a controller: it drives that control (Esc cancels)"));
  srow->addWidget(m_learn);
  srow->addWidget(separator());

  {
    constexpr std::array sources{FileSource, FolderSource, LiveSource, PinkNoiseSource};
    const auto sourceLabels = split(defs[Source].labels);
    QStringList labels;
    for(const auto source : sources)
      labels.append(sourceLabels.at(source));
    auto* c = new ChoiceField(labels);
    c->setFixedHeight(field_h);
    c->setMinimumWidth(100);
    c->setToolTip(tr("Choose a sound source. Use Freeze history to hold the live input."));
    connect(c, &ChoiceField::activated, this, [this, sources](int index) {
      auto source = sources.at(std::size_t(index));
      if(source == LiveSource && !m_remote.active() && m_history_frozen)
        source = CaptureSource;
      set(Source, source, From::Panel);
    });
    m_refresh[Source] = [c, sources](double source) {
      const auto item = int(source) == CaptureSource ? LiveSource : SoundSource(int(source));
      c->setIndex(int(std::find(sources.begin(), sources.end(), item) - sources.begin()));
    };
    m_widget[Source] = c;
    srow->addWidget(captioned(c, defs[Source].label, Source));
  }
  m_files = new QComboBox;
  m_files->setMinimumWidth(90);
  m_files->setFixedHeight(field_h);
  m_files->setToolTip(defs[FolderIndex].help);
  connect(m_files, &QComboBox::activated, this, [this](int i) { set(FolderIndex, i, From::Panel); });
  m_widget[FolderIndex] = m_files;
  m_refresh[FolderIndex] = [this](double v) {
    QSignalBlocker b(m_files);
    m_files->setCurrentIndex(int(v));
  };
  m_files->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  {
    auto* cb = captioned(m_files, tr("Sound in folder"), FolderIndex);
    cb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    cb->layout()->setAlignment(m_files, Qt::Alignment{});
    srow->addWidget(cb, 1);
  }
  {
    auto* c = addChoice(defs[SoundOrder]);
    c->setMinimumWidth(120);
    srow->addWidget(captioned(c, defs[SoundOrder].label, SoundOrder));
  }
  {
    auto* c = addChoice(defs[ScanFolder]);
    c->setMinimumWidth(100);
    srow->addWidget(captioned(c, defs[ScanFolder].label, ScanFolder));
  }
  srow->addWidget(captioned(addNumber(defs[SrcChannels], true), defs[SrcChannels].label, SrcChannels));
  srow->addWidget(captioned(addNumber(defs[ChannelOffset], true), defs[ChannelOffset].label, ChannelOffset));
  srow->addWidget(separator());
  m_library_chip = new QPushButton(tr("Library"));
  m_library_chip->setCheckable(true);
  m_library_chip->setFixedHeight(field_h);
  m_library_chip->setToolTip(tr("Show or hide the library of presets (Cmd P)"));
  m_map_chip = new QPushButton(tr("Mapping"));
  m_map_chip->setCheckable(true);
  m_map_chip->setFixedHeight(field_h);
  m_map_chip->setToolTip(tr("Show or hide the list of MIDI mappings, and their filters (Cmd M)"));
  srow->addWidget(m_library_chip);
  srow->addWidget(m_map_chip);
  m_fx_chip = new QPushButton(tr("Effects"));
  m_fx_chip->setCheckable(true);
  m_fx_chip->setFixedHeight(field_h);
  m_fx_chip->setToolTip(tr("Show the output effects (Cmd E)"));
  srow->addWidget(m_fx_chip);
  root->addWidget(top);
  root->addWidget(m_wave);

  m_capture_strip = frame("footer");
  auto* capture = new QHBoxLayout(m_capture_strip);
  capture->setContentsMargins(7, 3, 7, 3);
  m_arm_input = new QPushButton(tr("Arm input"));
  m_arm_input->setCheckable(true);
  connect(m_arm_input, &QPushButton::clicked, this, &MainWindow::armInput);
  m_history = new QComboBox;
  for(int seconds : {5, 10, 20})
    m_history->addItem(tr("%1 s").arg(seconds), seconds);
  m_history->setCurrentIndex(1);
  connect(m_history, &QComboBox::currentIndexChanged, this, [this] {
    m_host.setLiveSeconds(m_history->currentData().toInt());
    showSound();
  });
  m_freeze = new QPushButton(tr("Freeze history"));
  m_freeze->setCheckable(true);
  m_freeze->setToolTip(tr("Hold the recent audio. Click again to return to the live input."));
  connect(m_freeze, &QPushButton::clicked, this, [this](bool freeze) {
    if(freeze)
      acceptCapture(m_input.recent(m_history->currentData().toInt()));
    else
      set(Source, LiveSource, From::Project);
    updateCapture();
  });
  m_record = new QPushButton(tr("Record"));
  connect(m_record, &QPushButton::clicked, this, [this] {
    if(m_input.recording())
      finishCapture();
    else
      m_input.startRecording();
    updateCapture();
  });
  m_save_capture_button = new QPushButton(tr("Save WAV…"));
  m_save_capture_button->setEnabled(false);
  connect(m_save_capture_button, &QPushButton::clicked, this, &MainWindow::exportCapture);
  m_input_level = new QProgressBar;
  m_input_level->setRange(0, 60);
  m_input_level->setTextVisible(false);
  m_input_level->setFixedSize(72, 10);
  m_input_status = new QLabel;
  capture->addWidget(m_arm_input);
  capture->addWidget(m_history);
  capture->addWidget(m_freeze);
  capture->addWidget(m_record);
  capture->addWidget(m_save_capture_button);
  capture->addWidget(m_input_level);
  capture->addWidget(m_input_status, 1);
  root->addWidget(m_capture_strip);
  m_capture_strip->hide();

  // ---- The five cards: dials in a grid of equal cells, then what is a choice or a switch
  const auto toggle = [&](const Def& d) {
    auto* b = new QPushButton(d.label);
    b->setObjectName("toggle");
    b->setCheckable(true);
    b->setChecked(d.def > 0.5);
    b->setToolTip(d.help);
    b->setFixedHeight(field_h);
    b->setCursor(Qt::PointingHandCursor);
    const P id = d.id;
    connect(b, &QPushButton::toggled, this, [this, id](bool on) { set(id, on ? 1. : 0., From::Panel); });
    m_refresh[id] = [b](double v) { QSignalBlocker blk(b); b->setChecked(v > 0.5); };
    m_widget[id] = b;
    return b;
  };

  auto* cards = new QGridLayout;
  cards->setSpacing(5);
  root->addLayout(cards);
  const char* order[] = {"Play", "Grain", "Pitch", "Output", "Window"};
  for(const char* name : order)
  {
    auto* box = new QGroupBox(QString(name).toUpper());
    box->setObjectName("section");
    if(QString(name) == "Window")
      box->setMinimumWidth(170);
    auto* col = new QVBoxLayout(box);
    col->setContentsMargins(5, 4, 5, 5);
    col->setSpacing(3);
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(2);
    grid->setVerticalSpacing(3);
    col->addLayout(grid);
    auto* footer = new QGridLayout; // the choices, then the switches
    footer->setVerticalSpacing(3);
    footer->setHorizontalSpacing(4);
    col->addLayout(footer);
    int n = 0, frow = 0, tcol = 0;
    for(const Def& d : defs)
    {
      if(QString(d.section) != name || d.id == WinX || d.id == WinY || d.id == OutputPosition || isDeviation(d.id))
        continue;
      if(d.kind == Kind::Float || d.kind == Kind::Int)
      {
        QWidget* w;
        if(d.kind == Kind::Int)
          w = captioned(addNumber(d, false), d.label, d.id, Qt::AlignHCenter);
        else
        {
          const P dev = deviationOf(d.id);
          w = addRange(d, dev != Count ? &defs[dev] : nullptr);
        }
        w->setMinimumWidth(cell_w);
        grid->addWidget(w, n / 3, n % 3, Qt::AlignHCenter | Qt::AlignTop);
        n++;
      }
      else if(d.kind == Kind::Bool)
        footer->addWidget(toggle(d), 100, tcol++ % 2, 1, 1);
      else
      {
        auto* c = addChoice(d);
        auto* w = captioned(c, d.label, d.id);
        c->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        w->layout()->setAlignment(c, Qt::Alignment{});
        footer->addWidget(w, frow++, 0, 1, 2);
      }
    }
    for(int c = 0; c < 3; c++)
      grid->setColumnStretch(c, 1);
    if(QString(name) == "Window")
    {
      m_window = new WindowView;
      m_window->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
      connect(m_window, &WindowView::edited, this, [this](double x, double y) {
        set(WinX, x, From::Panel);
        set(WinY, y, From::Panel);
      });
      col->addWidget(m_window, 1);

      auto* windowValues = new QHBoxLayout;
      windowValues->setSpacing(6);
      for(const P id : {WinX, WinY})
      {
        const auto& d = defs[id];
        auto* field = new SliderField;
        field->setAccessibleName(tr(d.label));
        field->setDecimals(d.decimals);
        field->setRange(d.min, d.max);
        field->setSingleStep(0.01);
        field->setValue(d.def);
        field->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        field->setToolTip(tr(d.help));
        connect(field, &SliderField::valueEdited, this, [this, id](double v) { set(id, v, From::Panel); });
        m_refresh[id] = [field](double v) { field->setValue(v); };
        m_widget[id] = field;
        windowValues->addWidget(captioned(field, tr(d.label), id, Qt::Alignment{}), 1);
      }
      col->addLayout(windowValues);
    }
    else if(QString(name) == "Output")
    {
      m_output_routing_label = new QLabel(tr("Routing preview"));
      m_output_routing_label->setObjectName("caption");
      col->addWidget(m_output_routing_label);

      auto* scroll = new QScrollArea;
      scroll->setFrameShape(QFrame::NoFrame);
      scroll->setWidgetResizable(true);
      scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
      scroll->setFixedHeight(35 + scroll->horizontalScrollBar()->sizeHint().height());
      m_output_routing = new OutputRoutingView;
      scroll->setWidget(m_output_routing);
      col->addWidget(scroll);
      col->addStretch(1);
      m_widget[OutputPosition] = m_output_routing;
      m_refresh[OutputPosition] = [this](double v) { m_output_routing->setPosition(v); };
      connect(m_output_routing, &QSlider::valueChanged, this, [this] {
        set(OutputPosition, m_output_routing->position(), From::Panel);
      });
    }
    else
      col->addStretch(1);
    // Where each card sits: Pitch over Output share a column
    if(QString(name) == "Play")
      cards->addWidget(box, 0, 0, 2, 1);
    else if(QString(name) == "Grain")
      cards->addWidget(box, 0, 1, 2, 1);
    else if(QString(name) == "Pitch")
      cards->addWidget(box, 0, 2);
    else if(QString(name) == "Output")
      cards->addWidget(box, 1, 2);
    else
      cards->addWidget(box, 0, 3, 2, 1);
  }
  cards->setColumnStretch(0, 3);
  cards->setColumnStretch(1, 3);
  cards->setColumnStretch(2, 3);
  cards->setColumnStretch(3, 2);
  cards->setRowStretch(1, 1);

  m_status = new QLabel;
  m_osc_status = new QLabel;
  statusBar()->addWidget(m_status, 1);
  statusBar()->addPermanentWidget(m_osc_status);
  statusBar()->setSizeGripEnabled(false);

  // ---- The foot: trigger, a keyboard to play with, voices and level
  auto* foot = frame("footer");
  auto* bar = new QHBoxLayout(foot);
  bar->setContentsMargins(7, 4, 7, 4);
  bar->setSpacing(7);
  auto* trig = new QPushButton(tr("TRIGGER"));
  trig->setObjectName("trigger");
  trig->setFixedSize(92, 46);
  trig->setToolTip(tr("Plays one grain each time it is pressed"));
  connect(trig, &QPushButton::pressed, this, &MainWindow::trigger);
  m_trigger = trig;
  m_keys = new KeyboardStrip;
  m_keys->setToolTip(tr("MIDI notes 0–127. The computer keys A W S E D F T G Y H U J K start at C4."));
  m_keys->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  connect(m_keys, &KeyboardStrip::pressed, this, [this](int n) { note(n, 100); });
  connect(m_keys, &KeyboardStrip::released, this, [this](int n) { note(n, 0); });
  m_voices = new QLabel;
  m_voices->setObjectName("stat");
  m_meter = new LevelMeter;
  m_meter->setToolTip(tr("One peak meter per output channel, from -60 dB to full scale. Red indicates clipping."));
  auto* level = new QVBoxLayout;
  level->setSpacing(2);
  level->addWidget(m_voices);
  level->addWidget(m_meter);
  bar->addWidget(trig);
  bar->addWidget(m_keys, 1);
  bar->addWidget(separator());
  auto* outputMeters = new QWidget;
  outputMeters->setLayout(level);
  outputMeters->setFixedWidth(180);
  bar->addWidget(outputMeters);
  root->addStretch(1);
  root->addWidget(foot);
  root->addStretch(1);

  m_drawer = new QWidget(central);
  m_drawer->setFixedWidth(drawer_w);
  m_drawer->hide();
  m_drawer->setObjectName("drawer");
  auto* drawerLayout = new QVBoxLayout(m_drawer);
  drawerLayout->setContentsMargins(4, 4, 4, 4);
  m_drawer_tabs = new QTabWidget;
  drawerLayout->addWidget(m_drawer_tabs);
  m_drawer_tabs->addTab(buildMidiPanel(), tr("MIDI mapping"));
  m_fx_panel = new FxPanel(m_host);
  m_drawer_tabs->addTab(m_fx_panel, tr("Effects"));
  auto* close = new QToolButton;
  close->setText(QStringLiteral("×"));
  close->setAccessibleName(tr("Close drawer"));
  m_drawer_tabs->setCornerWidget(close);
  connect(close, &QToolButton::clicked, this, [this] { setDrawerOpen(1, false); });
  connect(m_drawer_tabs, &QTabWidget::currentChanged, this, &MainWindow::syncDrawerButtons);
  connect(m_library_chip, &QPushButton::clicked, this, [this](bool on) { setDrawerOpen(0, on); });
  connect(m_map_chip, &QPushButton::clicked, this, [this](bool on) { setDrawerOpen(1, on); });
  connect(m_fx_chip, &QPushButton::clicked, this, [this](bool on) { setDrawerOpen(2, on); });
  auto* view = menuBar()->addMenu(tr("View"));
  m_library_action = view->addAction(tr("Library of presets"), QKeySequence(Qt::CTRL | Qt::Key_P), this, [this] {
    setDrawerOpen(0, !m_library_chip->isChecked());
  });
  view->addAction(tr("MIDI mapping"), QKeySequence(Qt::CTRL | Qt::Key_M), this, [this] {
    setDrawerOpen(1, !m_map_chip->isChecked());
  });

  view->addAction(tr("Effects"), QKeySequence(Qt::CTRL | Qt::Key_E), this, [this] {
    if(!m_remote.active())
      setDrawerOpen(2, !m_fx_chip->isChecked());
  });

  m_computer_keyboard_action = view->addAction(tr("Play notes with computer keyboard"));
  m_computer_keyboard_action->setCheckable(true);
  m_computer_keyboard = QSettings().value("midi/computerKeyboard", true).toBool();
  m_computer_keyboard_action->setChecked(m_computer_keyboard);
  connect(m_computer_keyboard_action, &QAction::toggled, this, [this](bool enabled) {
    if(!enabled)
      releaseComputerKeys();
    m_computer_keyboard = enabled;
    QSettings().setValue("midi/computerKeyboard", enabled);
  });

#ifdef Q_OS_MACOS
  // The native menu bar moves AboutRole into the application menu above Settings.
  auto* aboutMenu = menuBar()->isNativeMenuBar() ? audio : menuBar()->addMenu(tr("Help"));
#else
  auto* aboutMenu = menuBar()->addMenu(tr("Help"));
#endif
  const auto aboutTitle = tr("About Krumb");
  auto* about = aboutMenu->addAction(aboutTitle, this, [this, aboutTitle] {
    QMessageBox::about(this, aboutTitle, tr("Krumb %1\n%2").arg(
        QApplication::applicationVersion(), QApplication::organizationName()));
  });
  about->setMenuRole(QAction::AboutRole);

  new QShortcut(Qt::Key_Space, this, [this] {
    set(Continuous, value(Continuous) > 0.5 ? 0. : 1., From::Panel);
  });
}

// What the presets button offers: the presets to recall, the current one to update, a new one from the state of the sound
void MainWindow::fillPresetMenu()
{
  m_preset_menu->clear();
  const auto& list = m_presets->presets();
  const int current = m_presets->currentPresetIndex();
  for(int i = 0; i < int(list.size()); i++)
  {
    auto* a = m_preset_menu->addAction(QString::fromStdString(list[std::size_t(i)].name));
    a->setCheckable(true);
    a->setChecked(i == current);
    connect(a, &QAction::triggered, this, [this, i] {
      m_presets->selectPreset(i);
      m_presets->recallPreset(i);
    });
  }
  if(!list.empty())
    m_preset_menu->addSeparator();
  auto* update = m_preset_menu->addAction(current >= 0 ? tr("Update “%1”").arg(QString::fromStdString(list[std::size_t(current)].name))
                                                       : tr("Update the current preset"));
  update->setEnabled(current >= 0);
  connect(update, &QAction::triggered, this, [this] {
    if(auto* b = m_presets->findChild<QPushButton*>("updatePreset"))
      b->click();
    statusBar()->showMessage(tr("Preset updated"), 3000);
  });
  connect(m_preset_menu->addAction(tr("New preset")), &QAction::triggered, this, [this] {
    m_presets->captureCurrent();
  });
}

void MainWindow::setDrawerOpen(int tab, bool on)
{
  if(tab == 0)
  {
    if(on == m_presets->isHidden())
    {
      auto* sections = static_cast<QSplitter*>(centralWidget());
      auto* instrument = sections->widget(0);
      if(on)
      {
        m_compact_height = height();
        const int baseHeight = m_compact_height + sections->handleWidth();
        instrument->setFixedHeight(instrument->height());
        setMaximumHeight(baseHeight + m_presets->maximumHeight());
        setMinimumHeight(baseHeight + m_presets->minimumHeight());
        m_presets->show();
        resize(width(), baseHeight + m_preset_height);
      }
      else
      {
        m_preset_height = std::clamp(m_presets->height(), m_presets->minimumHeight(), m_presets->maximumHeight());
        m_presets->hide();
        instrument->setMinimumHeight(0);
        instrument->setMaximumHeight(QWIDGETSIZE_MAX);
        setFixedHeight(m_compact_height);
      }
    }
    syncDrawerButtons();
    return;
  }
  const bool wasOpen = !m_drawer->isHidden();
  if(on)
    m_drawer_tabs->setCurrentIndex(tab - 1);

  if(on != wasOpen)
  {
    if(on)
    {
      const auto available = screen()->availableGeometry();
      m_drawer_expanded = frameGeometry().width() + drawer_w <= available.width();
      m_content->removeWidget(m_drawer);
      if(m_drawer_expanded)
      {
        const int right = frameGeometry().right() + drawer_w;
        if(right > available.right())
          move(x() - (right - available.right()), y());
        setFixedWidth(width() + drawer_w);
        m_content->addWidget(m_drawer, 0, 1);
      }
      else
        m_content->addWidget(m_drawer, 0, 0, Qt::AlignRight);
      m_drawer->show();
      m_drawer->raise();
    }
    else
    {
      m_drawer->hide();
      if(m_drawer_expanded)
        setFixedWidth(width() - drawer_w);
    }
  }
  syncDrawerButtons();
}

void MainWindow::syncDrawerButtons()
{
  const int tab = m_drawer->isHidden() ? -1 : m_drawer_tabs->currentIndex() + 1;
  m_library_chip->setChecked(!m_presets->isHidden());
  m_map_chip->setChecked(tab == 1);
  m_fx_chip->setChecked(tab == 2);
}

std::vector<std::pair<QString, QString>> MainWindow::scopes() const
{
  std::vector<std::pair<QString, QString>> result{{QStringLiteral("/"), tr("All")}};
  for(const Def& def : defs)
  {
    const auto address = path(def);
    const auto prefix = address.section('/', 0, 1);
    if(std::none_of(result.begin(), result.end(), [&](const auto& scope) { return scope.first == prefix; }))
      result.emplace_back(prefix, tr(def.section));
  }
  result.emplace_back(QStringLiteral("/mapping"), tr("Mapping"));
  result.emplace_back(QStringLiteral("/effects"), tr("Effects"));
  return result;
}

QString MainWindow::presetValueLabel(const std::string& path, const std::string& value) const
{
  if(path == "/effects/chain")
  {
    const auto state = snapshotState(value);
    const auto count = state.value("effects").toArray().size();
    if(count == 0)
      return tr("No effects");
    const auto summary = count == 1 ? tr("1 effect") : tr("%1 effects").arg(count);
    return state.value("enabled").toBool(true) ? summary : tr("%1 · Bypassed").arg(summary);
  }
  if(path == "/mapping/state")
  {
    const auto count = snapshotState(value).value("interactions").toArray().size();
    if(count == 0)
      return tr("No MIDI mappings");
    return count == 1 ? tr("1 MIDI mapping") : tr("%1 MIDI mappings").arg(count);
  }
  return {};
}

void MainWindow::queueParameterSync()
{
  if(m_parameter_sync_pending)
    return;
  m_parameter_sync_pending = true;
  QTimer::singleShot(0, this, [this] {
    m_parameter_sync_pending = false;
    syncParameterTree();
  });
}

void MainWindow::syncParameterTree()
{
  using Parameter = pxs::core::tree::Parameter;
  using Type = Parameter::Type;
  std::map<std::string, QJsonValue> current;
  const auto publish = [&](bool effects, const char* prefix, const QJsonObject& state) {
    visitFields(state, {}, [&](const QStringList& route, const QJsonValue& value) {
      const auto address = fieldAddress(prefix, route);
      current.emplace(address, value);
      const auto old = m_dynamic_parameters.find(address);
      if(old != m_dynamic_parameters.end() && old->second.type() == value.type())
      {
        if(old->second != value)
          m_tree.changed(address);
        return;
      }
      if(old != m_dynamic_parameters.end())
        m_tree.remove(address);

      const bool integral = !effects && value.isDouble() && std::abs(value.toDouble()) <= std::numeric_limits<int>::max()
                            && std::trunc(value.toDouble()) == value.toDouble()
                            && (route.last() == "channel" || route.last() == "number" || route.last() == "argument");
      std::vector<std::string> choices;
      if(!effects && route.size() == 3 && route.first() == "interactions" && value.isString())
      {
        if(route.last() == "source")
          choices = {"keyboard", "midi", "osc", "internal", "audio", "device"};
        else if(route.last() == "message")
          choices = {"cc", "note", "pitch_bend", "program"};
        else if(route.last() == "takeover")
          choices = {"jump", "pickup"};
      }
      const auto type = !choices.empty() ? Type::Choice : value.isBool() ? Type::Bool
                      : value.isString() ? Type::Text : integral ? Type::Int : Type::Float;
      auto parameter = std::make_unique<Parameter>(address, route.last().toStdString(), type);
      if(!choices.empty())
        parameter->choices(std::move(choices));
      if(value.isDouble() && (!effects || !m_fx_panel->configureField(route, *parameter)))
        parameter->range(-1.e12, 1.e12).unbounded();
      const bool readOnly = effects && route.last() == "kind";
      if(readOnly)
        parameter->readOnly();
      parameter->bind(
          [this, effects, route] {
            return pxs::convert::fromJson(fieldValue(effects ? m_fx_panel->state() : m_map->toJson(), route));
          },
          [this, effects, route, readOnly](const pxs::core::Value& input) {
            if(readOnly)
              return;
            const auto value = pxs::convert::toJson(input);
            if(value.isNull() || (value.isDouble() && !std::isfinite(value.toDouble())))
              return;
            if(effects)
              m_fx_panel->writeField(route, value);
            else
            {
              const auto state = m_map->toJson();
              if(fieldValue(state, route) != value)
                m_map->load(replaceField(state, route, value).toObject(), nullptr);
            }
          });
      m_tree.add(address, std::move(parameter));
    });
    if(effects)
      for(const auto item : state.value("effects").toArray())
      {
        const auto effect = item.toObject();
        const auto address = fieldAddress(prefix, {"effects", "@" + effect.value("id").toString()});
        if(auto* node = m_tree.find(address))
          node->label = effect.value("kind").toString().toStdString();
      }
  };
  publish(false, "/mapping/parameters", m_map->toJson());
  publish(true, "/effects/parameters", m_fx_panel->state());
  for(const auto& [address, value] : m_dynamic_parameters)
    if(!current.contains(address))
    {
      m_tree.remove(address);
      auto parent = address.substr(0, address.rfind('/'));
      while(parent != "/effects" && parent != "/mapping")
      {
        const auto* node = m_tree.find(parent);
        if(!node || node->access || !node->children().empty())
          break;
        m_tree.remove(parent);
        parent.resize(parent.rfind('/'));
      }
    }
  m_dynamic_parameters = std::move(current);
}

bool MainWindow::recallPreset(int index)
{
  auto preset = m_presets->presets().at(std::size_t(index));
  for(const std::string path : {"/effects/chain", "/mapping/state"})
  {
    const auto entry = preset.values.find(path);
    if(entry == preset.values.end())
      continue;
    const auto saved = snapshotState(entry->second);
    if(saved.isEmpty())
      continue;
    const bool effects = path == "/effects/chain";
    const char* prefix = effects ? "/effects/parameters" : "/mapping/parameters";
    const auto live = effects ? m_fx_panel->state() : m_map->toJson();
    QJsonValue restored = saved;
    bool hasFields = false;
    visitFields(saved, {}, [&](const QStringList& route, const QJsonValue& value) {
      if(!preset.values.contains(fieldAddress(prefix, route)))
        return;
      hasFields = true;
      // Preserve the starting value of controls that will be recalled individually.
      const auto current = fieldValue(live, route);
      if(current.type() == value.type())
        restored = replaceField(restored, route, current);
    });
    if(!hasFields)
      continue; // A scope can capture a snapshot with its timing and omit the individual fields.
    const auto* node = m_tree.find(path);
    if(node && !node->locked && restored.toObject() != live)
    {
      if(effects)
        m_fx_panel->restore(restored.toObject());
      else
        m_map->load(restored.toObject(), nullptr);
    }
    preset.removeParameter(path);
  }
  syncParameterTree();
  m_preset_playback.start(m_tree, preset);
  return true;
}

void MainWindow::declare()
{
  using namespace pxs::core::tree;
  for(const Def& d : defs)
  {
    const P id = d.id;
    const auto type = d.kind == Kind::Float  ? pxs::core::tree::Parameter::Type::Float
                      : d.kind == Kind::Int  ? pxs::core::tree::Parameter::Type::Int
                      : d.kind == Kind::Bool ? pxs::core::tree::Parameter::Type::Bool
                                             : pxs::core::tree::Parameter::Type::Choice;
    auto p = std::make_unique<pxs::core::tree::Parameter>(d.address, d.label, type);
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
  const auto addState = [this](const char* path, const char* name, auto read, auto restore) {
    auto state = std::make_unique<pxs::core::tree::Parameter>(path, name, pxs::core::tree::Parameter::Type::Text);
    state->bind(
        [read] {
          return pxs::core::Value(QJsonDocument(read()).toJson(QJsonDocument::Compact).toStdString());
        },
        [restore](const pxs::core::Value& value) {
          if(const auto* raw = value.get<std::string>())
          {
            const auto document = QJsonDocument::fromJson(QByteArray::fromStdString(*raw));
            if(document.isObject())
              restore(document.object());
          }
        });
    m_tree.add(path, std::move(state));
  };
  addState("/mapping/state", "MIDI assignments", [this] { return m_map->toJson(); },
           [this](const QJsonObject& state) { m_map->load(state, nullptr); });
  addState("/effects/chain", "Effect chain", [this] { return m_fx_panel->state(); },
           [this](const QJsonObject& state) { m_fx_panel->restore(state); });
  connect(m_map.get(), &MidiMap::changed, this, &MainWindow::queueParameterSync);
  connect(m_map.get(), &MidiMap::fieldsEdited, this, &MainWindow::queueParameterSync);
  m_fx_panel->changed = [this] { queueParameterSync(); };
  syncParameterTree();

  m_tree.addAction("/play/trigger", "N", [this](const pxs::core::ValueList&) {
    trigger();
    return true;
  }, "Plays one grain");
  // /krumb/midi/note <note> <velocity>: velocity 0 is a note off
  m_tree.addAction("/midi/note", "ii", [this](const pxs::core::ValueList& a) {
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
  {
    m_host.set(id, value);
    if(id == Source && (value == double(CaptureSource) || value == double(LiveSource)))
      m_history_frozen = value == double(CaptureSource);
  }
  if(!m_remote.active()
     && (from != From::Panel || id == Position || id == SampleStart || id == SampleEnd || id == Duration
         || id == WinX || id == WinY))
    if(m_refresh[id])
      m_refresh[id](value);
  if(from != From::Osc)
    m_tree.changed(path(d).toStdString());
  if(id == WinMode || id == WinX || id == WinY)
    m_window->set(int(this->value(WinMode)), this->value(WinX), this->value(WinY));
  if(!m_remote.active() && (id == Source || id == FolderIndex))
  {
    showSound();
    if(id == Source)
      updateCapture();
  }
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
  if(!active)
    releaseComputerKeys();
  else
    m_computer_notes.fill(false);
  statusBar()->clearMessage();
  if(active)
  {
    armInput(false);
    m_forward_midi.store(true);
    for(int key = 0; key < 128; ++key)
      m_host.midi(0x80, uint8_t(key), 0);
    m_audio->stop();
    setDrawerOpen(0, false);
    if(m_drawer_tabs->currentIndex() == 1)
      setDrawerOpen(2, false);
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
  m_arm_input_action->setEnabled(!active);
  updateCapture();
  m_library_action->setEnabled(!active);
  m_library_chip->setEnabled(!active);
  m_drawer_tabs->setTabEnabled(1, !active);
  m_fx_chip->setEnabled(!active);
  m_preset_button->setEnabled(!active);
  m_wave->setVisible(!active);
  m_meter->setVisible(!active || !m_remote.outputPeaks().empty());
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
    m_meter->setVisible(!m_remote.outputPeaks().empty());
    if(m_remote.online())
      m_meter->setLevels(m_remote.outputPeaks(), 5);
    else
      m_meter->setLevels(std::span<const float>{});
    showOutputRouting(m_remote.online() ? std::span<const float>(m_remote.outputPeaks())
                                        : std::span<const float>{}, 5);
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
    if(!isDeviation(def.id) && def.id != OutputPosition)
      on(def.id, true);
  m_window->setEnabled(!m_remote.active() || m_remote.online());
  const bool folder = int(v(Source)) == FolderSource;
  on(FolderIndex, folder);
  on(SoundOrder, folder);
  on(ScanFolder, folder);
  const int source = int(v(Source));
  const bool sound = m_remote.active() || (folder ? !m_lib->folder.empty()
                     : source == LiveSource ? m_input.active() : bool(m_lib->singleSound(source)));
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
  const int channels = std::clamp(m_audio->channels() > 0 ? m_audio->channels() : m_audio_settings.channels,
                                  1, Host::meteredOutputs);
  std::array<float, Host::meteredOutputs> peaks;
  for(int channel = 0; channel < Host::meteredOutputs; ++channel)
    peaks[channel] = m_host.takeOutputPeak(channel);
  const auto visible = std::span(peaks).first(channels);
  m_meter->setLevels(visible);
  showOutputRouting(visible);
}

void MainWindow::showOutputRouting(std::span<const float> peaks, unsigned ticks)
{
  const bool remote = m_remote.active();
  const int requested = int(value(OutChannels));
  const int outputs = peaks.empty() ? std::max(requested, 1) : int(peaks.size());
  const int channels = std::clamp(remote ? requested : m_host.outputs(), 1, outputs);
  const int mode = int(value(ChannelMode));
  const float spread = float(value(Spread));
  const bool manual = mode == ManualOutput;
  const auto last = remote ? Granola::Granola::OutputRoute{} : m_host.outputRoute();
  const bool useLast = !manual && last.channels == channels && last.mode == mode && last.spread == spread;
  const float manualPosition = float(value(OutputPosition));
  const float position = manual ? manualPosition * float(channels - 1)
                               : mode == RandomOutput ? 0.5f * float(channels - 1)
                               : mode == PerFileOutput ? float(int(value(FolderIndex)) % channels) : 0.f;
  const auto pan = useLast ? last.pan : Granola::Granola::output_pan(spread, channels, position, int(std::round(position)));
  m_output_routing_label->setText(manual ? tr("New grain routing")
                                        : useLast ? tr("Last grain routing") : tr("Routing preview"));
  m_output_routing->setPosition(manualPosition);
  m_output_routing->setRouting(outputs, channels, pan, peaks, ticks, manual,
                              manual && (!remote || m_remote.writable(OutputPosition)));
}

void MainWindow::startAudio()
{
  if(!m_audio->start(m_audio_settings))
  {
    m_status->setText(tr("Audio output unavailable"));
    statusBar()->showMessage(m_audio->error(), 10000);
  }
  else if(m_audio->channels() != m_audio_settings.channels)
    m_status->setText(tr("%1 Hz · %2 output channels (%3 requested)")
                          .arg(m_audio->rate()).arg(m_audio->channels()).arg(m_audio_settings.channels));
  else
    m_status->setText(tr("%1 Hz · %2 output channels").arg(m_audio->rate()).arg(m_audio->channels()));
}

// One listener for every controller: the notes go to the keyboard of the input chosen in the settings, the rest to the mappings
void MainWindow::openMidi()
{
  if(!pxs::midi::available())
  {
    const QString message = tr("MIDI is unavailable in this build.");
    m_learn->setEnabled(false);
    m_learn->setToolTip(message);
    m_map_hint->setText(message);
    return;
  }
  m_map->setThru([this](const InteractionEvent& e) { onMidiEvent(e); });
  m_map->setWanted(true);
}

void MainWindow::onMidiEvent(const InteractionEvent& e)
{
  if(e.source != InteractionSource::Midi || e.message != MidiMessageKind::Note)
    return;
  {
    QMutexLocker lock(&m_midi_lock);
    if(m_midi_name.isEmpty() || e.port != m_midi_name)
      return;
  }
  if(m_map->claims(e)) // a pad that is mapped to a control is that control's, not a note
    return;
  const int key = e.number, vel = int(std::lround(e.value * 127.));
  if(m_forward_midi.load())
    QMetaObject::invokeMethod(this, [this, key, vel] {
      if(m_remote.active())
        note(key, vel);
    }, Qt::QueuedConnection);
  else
  {
    m_host.midi(vel > 0 ? 0x90 : 0x80, uint8_t(key), uint8_t(vel));
    QMetaObject::invokeMethod(m_keys, [this, key, vel] { m_keys->setHeld(key, vel > 0); }, Qt::QueuedConnection);
  }
}

void MainWindow::applicationSettings()
{
  QDialog dlg(this);
  dlg.setWindowTitle(tr("Krumb Settings"));
  auto* layout = new QVBoxLayout(&dlg);
  auto* tabs = new QTabWidget;
  layout->addWidget(tabs);
  auto* audioPage = new QWidget;
  auto* form = new QFormLayout(audioPage);
  tabs->addTab(audioPage, tr("Audio"));
  tabs->setTabEnabled(0, !m_remote.active());
  auto* midiPage = new QWidget;
  auto* midiForm = new QFormLayout(midiPage);
  tabs->addTab(midiPage, tr("MIDI"));
  auto* presetsPage = new QWidget;
  auto* presetsForm = new QFormLayout(presetsPage);
  tabs->addTab(presetsPage, tr("Presets"));
  auto* fade = new QDoubleSpinBox;
  fade->setRange(0., 3600.);
  fade->setDecimals(3);
  fade->setSingleStep(0.1);
  fade->setSuffix(tr(" s"));
  fade->setValue(QSettings().value("presets/defaultFade", 1.).toDouble());
  presetsForm->addRow(tr("Default preset fade"), fade);
  auto* keyboard = new QCheckBox(tr("Play notes with computer keyboard"));
  keyboard->setChecked(m_computer_keyboard);
  midiForm->addRow(keyboard);
  auto* device = new QComboBox;
  device->addItem(tr("Default output"), QByteArray{});
  for(const auto& d : QMediaDevices::audioOutputs())
    device->addItem(d.description(), d.id());
  if(!m_audio_settings.device.isEmpty() && device->findData(m_audio_settings.device) < 0)
    device->addItem(tr("Unavailable output"), m_audio_settings.device);
  device->setCurrentIndex(std::max(0, device->findData(m_audio_settings.device)));
  auto* input = new QComboBox;
  input->addItem(tr("Default input"), QByteArray{});
  for(const auto& d : QMediaDevices::audioInputs())
    input->addItem(d.description(), d.id());
  if(!m_audio_settings.inputDevice.isEmpty() && input->findData(m_audio_settings.inputDevice) < 0)
    input->addItem(tr("Unavailable input"), m_audio_settings.inputDevice);
  input->setCurrentIndex(std::max(0, input->findData(m_audio_settings.inputDevice)));
  auto* inputChannels = new QSpinBox;
  inputChannels->setRange(1, 8);
  inputChannels->setValue(m_audio_settings.inputChannels);
  auto* rate = new QComboBox;
  rate->addItem(tr("Device's"), 0);
  for(int r : {44100, 48000, 88200, 96000, 192000})
    rate->addItem(QString("%1 Hz").arg(r), r);
  rate->setCurrentIndex(std::max(0, rate->findData(m_audio_settings.rate)));
  auto* channels = new QSpinBox;
  channels->setRange(1, Host::meteredOutputs);
  channels->setValue(m_audio_settings.channels);
  const auto selectedOutput = [device] {
    const auto id = device->currentData().toByteArray();
    for(const auto& candidate : QMediaDevices::audioOutputs())
      if(candidate.id() == id)
        return candidate;
    return QMediaDevices::defaultAudioOutput();
  };
  auto* outputLimit = new QLabel;
  const auto showOutputLimit = [outputLimit, selectedOutput] {
    const auto output = selectedOutput();
    outputLimit->setText(output.isNull() ? tr("No audio output")
        : tr("%1 · up to %2 output channels").arg(output.description()).arg(output.maximumChannelCount()));
  };
  connect(device, &QComboBox::currentIndexChanged, &dlg, showOutputLimit);
  showOutputLimit();
  auto* buffer = new QSpinBox;
  buffer->setRange(5, 500);
  buffer->setSuffix(" ms");
  buffer->setValue(m_audio_settings.bufferMs);
  form->addRow(tr("Output device"), device);
  form->addRow(tr("Sample rate"), rate);
  form->addRow(tr("Output channels"), channels);
  form->addRow(QString{}, outputLimit);
  form->addRow(tr("Buffer"), buffer);
  form->addRow(tr("Input device"), input);
  form->addRow(tr("Input channels"), inputChannels);
  QComboBox* midi = nullptr;
  if(pxs::midi::available())
  {
    midi = new QComboBox;
    midi->addItem(tr("None"), QString{});
    for(const auto& n : pxs::midi::inputNames())
      midi->addItem(n, n);
    if(!m_midi_name.isEmpty() && midi->findData(m_midi_name) < 0)
      midi->addItem(tr("%1 (unavailable)").arg(m_midi_name), m_midi_name);
    midi->setCurrentIndex(std::max(0, midi->findData(m_midi_name)));
    midiForm->addRow(tr("MIDI input"), midi);
  }
  else
    midiForm->addRow(tr("MIDI input"), new QLabel(tr("Not available in this build")));
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
  layout->addWidget(buttons);
  if(dlg.exec() != QDialog::Accepted)
    return;

  QSettings().setValue("presets/defaultFade", fade->value());
  m_presets->setDefaultFade(fade->value());
  m_computer_keyboard_action->setChecked(keyboard->isChecked());
  if(midi && midi->currentData().toString() != m_midi_name)
  {
    QMutexLocker lock(&m_midi_lock);
    m_midi_name = midi->currentData().toString();
    QSettings().setValue("midi/input", m_midi_name);
  }

  if(m_remote.active()
     || (m_audio_settings.device == device->currentData().toByteArray()
         && m_audio_settings.inputDevice == input->currentData().toByteArray()
         && m_audio_settings.inputChannels == inputChannels->value()
         && m_audio_settings.rate == rate->currentData().toInt()
         && m_audio_settings.channels == channels->value()
         && m_audio_settings.bufferMs == buffer->value()))
    return;
  const int outputCount = std::min(channels->value(), std::max(1, selectedOutput().maximumChannelCount()));
  if(!m_fx_panel->supportsOutputCount(outputCount))
  {
    QMessageBox::information(this, tr("Audio and MIDI"),
        tr("The effects chain is too large for %1 outputs. Remove an effect before increasing the output count.").arg(outputCount));
    return;
  }

  const int before = m_audio->rate();
  const bool restartInput = m_input.active()
      && (m_audio_settings.inputDevice != input->currentData().toByteArray()
          || m_audio_settings.inputChannels != inputChannels->value());
  if(restartInput)
    armInput(false);
  m_audio_settings.inputDevice = input->currentData().toByteArray();
  m_audio_settings.inputChannels = inputChannels->value();
  m_audio_settings.device = device->currentData().toByteArray();
  m_audio_settings.rate = rate->currentData().toInt();
  m_audio_settings.channels = channels->value();
  m_audio_settings.bufferMs = buffer->value();
  m_audio_settings.save();
  startAudio();
  if(m_audio->rate() != before)
  {
    setLibrary(std::make_shared<Library>(*m_lib));
    reloadSounds();
  }
  m_fx_panel->refresh();
  if(restartInput)
    armInput(true);
}

void MainWindow::armInput(bool on)
{
  if(!on)
  {
    finishCapture();
    if(m_input.active())
    {
      m_input.stop();
      setLibrary(std::make_shared<Library>(*m_lib));
    }
    updateCapture();
    return;
  }
  if(m_remote.active() || m_input.active() || m_requesting_input)
    return;

#ifdef Q_OS_MACOS
  const auto status = microphonePermission();
  if(status == MicrophonePermission::Undetermined)
  {
    m_requesting_input = true;
    requestMicrophonePermission([window = QPointer<MainWindow>(this)](bool granted) {
      if(!window)
        return;
      window->m_requesting_input = false;
      if(granted && window->isVisible())
        window->armInput(true);
      else if(!granted)
        window->statusBar()->showMessage(tr("Microphone permission was denied."), 8000);
      window->updateCapture();
    });
    updateCapture();
    return;
  }
  if(status == MicrophonePermission::Denied)
  {
    QMessageBox dialog(QMessageBox::Information, tr("Microphone access"),
        tr("Allow Krumb under Privacy & Security → Microphone, then click Arm input again."),
        QMessageBox::Close, this);
    auto* settings = dialog.addButton(tr("Open System Settings"), QMessageBox::ActionRole);
    dialog.exec();
    if(dialog.clickedButton() == settings)
      QDesktopServices::openUrl(QUrl(QStringLiteral("x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone")));
    updateCapture();
    return;
  }
#endif

  if(m_input.start(m_audio_settings))
    setLibrary(std::make_shared<Library>(*m_lib));
  else
    statusBar()->showMessage(m_input.error(), 8000);
  updateCapture();
}

void MainWindow::updateCapture()
{
  const bool local = !m_remote.active();
  const bool active = m_input.active();
  const int source = int(m_host.get(Source));
  m_capture_strip->setVisible(local && (active || source == CaptureSource || source == LiveSource));
  m_arm_input_action->setChecked(active);
  m_arm_input->setChecked(active);
  m_arm_input->setText(active ? tr("Disarm input") : tr("Arm input"));
  m_arm_input->setEnabled(!m_requesting_input);
  const bool canSave = local && !m_input.recording() && bool(m_capture_raw);
  m_export_capture->setEnabled(canSave);
  m_save_capture_button->setEnabled(canSave);
  m_record->setEnabled(active);
  m_record->setText(m_input.recording() ? tr("Stop recording") : tr("Record"));
  const double seconds = std::min(double(m_history->currentData().toInt()), m_input.bufferedSeconds());
  const bool frozen = source == CaptureSource;
  m_freeze->setChecked(frozen);
  m_freeze->setEnabled(frozen || (active && seconds > 0.));
  if(m_input.recording())
    m_input_status->setText(tr("Recording · %1 s").arg(m_input.recordedSeconds(), 0, 'f', 1));
  else if(frozen)
    m_input_status->setText(m_capture_raw ? tr("Frozen · %1 s").arg(m_capture_raw->seconds(), 0, 'f', 1)
                                        : tr("Frozen audio unavailable"));
  else
    m_input_status->setText(active ? tr("%1 s in history").arg(seconds, 0, 'f', 1) : tr("Input is off"));
  const float peak = m_input.takePeak();
  m_input_level->setValue(std::clamp(int(60. + 20. * std::log10(std::max(0.001f, peak))), 0, 60));
}

void MainWindow::acceptCapture(std::shared_ptr<Sound> sound, bool select)
{
  if(!sound)
  {
    if(select)
      statusBar()->showMessage(tr("There is no audio to capture yet."), 3000);
    return;
  }
  m_capture_id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  if(!select)
  {
    const auto id = QFileInfo(QString::fromStdString(sound->path)).completeBaseName().mid(8);
    if(const QUuid uuid(id); !uuid.isNull())
      m_capture_id = uuid.toString(QUuid::WithoutBraces);
  }
  sound->name = tr("Audio capture").toStdString();
  m_capture_raw = std::move(sound);
  auto lib = std::make_shared<Library>(*m_lib);
  lib->capture = soundAtRate(m_capture_raw, m_audio->rate());
  setLibrary(lib);
  if(select && !m_remote.active())
    set(Source, CaptureSource, From::Project);
  updateCapture();
}

void MainWindow::finishCapture()
{
  if(m_input.recording())
    acceptCapture(m_input.finishRecording());
}

void MainWindow::exportCapture()
{
  if(!m_capture_raw)
    return;
  QString path = QFileDialog::getSaveFileName(this, tr("Export capture"), "Krumb capture.wav", tr("WAV audio (*.wav)"));
  if(path.isEmpty())
    return;
  if(!path.endsWith(".wav", Qt::CaseInsensitive))
    path += ".wav";
  if(!writeWave(*m_capture_raw, path))
    QMessageBox::warning(this, "Krumb", tr("Cannot write %1").arg(path));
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
void MainWindow::loadFile(const QString& p, bool select)
{
  m_file_loading = true;
  statusBar()->showMessage(tr("Reading %1…").arg(p));
  m_wave->setLoading(tr("Loading %1…").arg(QFileInfo(p).fileName()));
  m_loader.loadFile(p, m_audio->rate(), select);
}
void MainWindow::loadFolder(const QString& d, bool select)
{
  m_folder_loading = true;
  statusBar()->showMessage(tr("Reading %1…").arg(d));
  m_wave->setLoading(tr("Loading %1…").arg(QFileInfo(d).fileName()));
  m_loader.loadFolder(d, m_audio->rate(), select);
}

void MainWindow::reloadSounds()
{
  if(m_lib->file)
    loadFile(QString::fromStdString(m_lib->file->path), false);
  if(!m_folder_paths.isEmpty())
  {
    m_folder_loading = true;
    m_loader.loadPaths(QString::fromStdString(m_lib->folderPath), m_folder_paths, m_audio->rate(), false);
  }
  else if(!m_lib->folderPath.empty() && m_missing_folder.isEmpty())
    loadFolder(QString::fromStdString(m_lib->folderPath), false);
}

void MainWindow::setLibrary(std::shared_ptr<Library> lib)
{
  const int rate = m_audio->rate() > 0 ? m_audio->rate() : 48000;
  if(m_capture_raw && (!lib->capture || lib->capture->rate != rate))
    lib->capture = soundAtRate(m_capture_raw, rate);
  if(!lib->pinkNoise || lib->pinkNoise->rate != rate)
    lib->pinkNoise = makePinkNoise(rate);
  lib->live = m_input.history();
  m_lib = lib;
  m_host.setLibrary(std::make_shared<Library>(*lib));
  if(m_remote.active())
    return;
  refreshSoundList();
  statusBar()->showMessage(tr("Sounds ready"), 3000);
  showSound();
  updateEnabled();
}

void MainWindow::grainsByTime(double seconds)
{
  // In Region mode a grain is a part of the sound: several seconds each in a long
  // one, and what is changed is heard that much later
  constexpr double longSound = 60.;
  if(seconds < longSound || m_host.get(DurationMode) > 0.5)
    return;
  set(DurationMode, 1, From::Project);
  statusBar()->showMessage(tr("Long sound: Duration mode set to Time"), 8000);
}

void MainWindow::showSound()
{
  const int source = int(m_host.get(Source));
  if(source == LiveSource && m_lib->live)
  {
    m_shown.reset();
    m_wave->setLive(m_lib->live, m_history->currentData().toInt());
    return;
  }
  auto shown = m_lib->singleSound(source);
  if(source == FolderSource && !m_lib->folder.empty())
  {
    int i = m_host.currentFile();
    if(i < 0 || i >= int(m_lib->folder.size()))
      i = std::clamp(int(m_host.get(FolderIndex)), 0, int(m_lib->folder.size()) - 1);
    shown = m_lib->folder[std::size_t(i)];
  }
  if(shown != m_shown || (!shown && m_wave->hasLiveInput()))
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

void MainWindow::releaseComputerKeys()
{
  for(int n = 0; n < int(m_computer_notes.size()); ++n)
    if(std::exchange(m_computer_notes[n], false))
      note(n, 0);
}

void MainWindow::keyPressEvent(QKeyEvent* e)
{
  const int n = noteOfKey(e->key());
  if(m_computer_keyboard && n >= 0 && !e->modifiers())
  {
    if(!e->isAutoRepeat() && !std::exchange(m_computer_notes[n], true))
      note(n, 100);
    e->accept();
    return;
  }
  QMainWindow::keyPressEvent(e);
}

void MainWindow::keyReleaseEvent(QKeyEvent* e)
{
  const int n = noteOfKey(e->key());
  if(n >= 0 && m_computer_notes[n])
  {
    if(!e->isAutoRepeat())
    {
      m_computer_notes[n] = false;
      note(n, 0);
    }
    e->accept();
    return;
  }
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
  m_history_frozen = false;
  for(const Def& d : defs)
    set(d.id, d.def, From::Project);
  m_preset_playback.clear();
  m_presets->setPresets({});
  m_fx_panel->restore({});
  m_map->clear();
  m_loader.invalidate();
  m_file_loading = m_folder_loading = false;
  m_missing_file.clear();
  m_missing_folder.clear();
  m_missing_capture.clear();
  m_folder_paths.clear();
  m_unavailable_folder_paths.clear();
  updateMediaStatus();
  m_input.stop();
  m_capture_raw.reset();
  m_capture_id.clear();
  m_lib = std::make_shared<Library>();
  setLibrary(m_lib);
  updateCapture();
  setProjectPath({});
}

void MainWindow::openProject()
{
#ifdef Q_OS_MACOS
  const QString d = QFileDialog::getOpenFileName(this, tr("Open project"), {}, tr("KRUMB project (*.krumb)"));
#else
  const QString d = QFileDialog::getExistingDirectory(this, tr("Open project"), {}, QFileDialog::ShowDirsOnly);
#endif
  if(!d.isEmpty())
    readProject(d);
}

bool MainWindow::hasMissingMedia() const
{
  return (!m_file_loading && !m_missing_file.isEmpty())
      || (!m_folder_loading && (!m_missing_folder.isEmpty() || !m_unavailable_folder_paths.isEmpty()))
      || !m_missing_capture.isEmpty();
}

void MainWindow::updateMediaStatus()
{
  m_relink_media->setEnabled(hasMissingMedia());
  if(hasMissingMedia())
    statusBar()->showMessage(tr("Some audio is missing. Use File → Relink Missing Media…"), 8000);
}

void MainWindow::relinkMissing()
{
  const auto choose = [this](const QString& name, const QString& original, const QString& filter) {
    return QFileDialog::getOpenFileName(this, name, QFileInfo(original).absolutePath(), filter);
  };
  if(!m_file_loading && !m_missing_file.isEmpty())
  {
    const auto found = choose(tr("Locate %1").arg(QFileInfo(m_missing_file).fileName()), m_missing_file, {});
    if(!found.isEmpty())
      loadFile(found, false);
  }
  if(!m_missing_capture.isEmpty())
  {
    const auto found = choose(tr("Locate the recorded audio"), m_missing_capture, tr("WAV audio (*.wav)"));
    if(!found.isEmpty())
    {
      if(auto sound = readCaptureWave(found))
      {
        m_missing_capture.clear();
        acceptCapture(std::move(sound), false);
      }
      else
        QMessageBox::warning(this, "Krumb", tr("Cannot read the capture at %1.").arg(found));
    }
  }

  if(!m_folder_loading && (!m_missing_folder.isEmpty() || !m_unavailable_folder_paths.isEmpty()))
  {
    const auto previous = m_missing_folder.isEmpty() ? QString::fromStdString(m_lib->folderPath) : m_missing_folder;
    QMessageBox options(QMessageBox::Information, tr("Relink folder sounds"),
                        tr("Locate the folder or choose replacements for individual sounds."),
                        QMessageBox::Cancel, this);
    auto* folder = options.addButton(tr("Locate Folder…"), QMessageBox::ActionRole);
    auto* files = options.addButton(tr("Locate Files…"), QMessageBox::ActionRole);
    files->setEnabled(!m_folder_paths.isEmpty());
    options.exec();
    if(options.clickedButton() == folder)
    {
      const auto found = QFileDialog::getExistingDirectory(this, tr("Locate audio folder"), previous);
      if(!found.isEmpty())
      {
        if(m_folder_paths.isEmpty())
          loadFolder(found, false);
        else
        {
          for(auto& path : m_folder_paths)
          {
            const auto candidate = QDir(found).filePath(QFileInfo(path).fileName());
            if(QFileInfo(candidate).isFile())
              path = candidate;
          }
          m_folder_loading = true;
          m_loader.loadPaths(found, m_folder_paths, m_audio->rate(), false);
        }
      }
    }
    else if(options.clickedButton() == files)
    {
      for(auto& path : m_folder_paths)
        if(m_unavailable_folder_paths.contains(path))
        {
          const auto found = choose(tr("Locate %1").arg(QFileInfo(path).fileName()), path, {});
          if(found.isEmpty())
            break;
          path = found;
        }
      m_folder_loading = true;
      m_loader.loadPaths(previous, m_folder_paths, m_audio->rate(), false);
    }
  }
  updateMediaStatus();
}

// A project is a folder: project.json (the values by address, the presets
// with their fades), and the sounds it plays, copied in sounds/
namespace
{
constexpr int project_version = 1;

bool copySound(const QString& from, const QString& to)
{
  const QFileInfo src(from), dst(to);
  if(!src.isFile())
    return false;
  if(src.canonicalFilePath() == dst.canonicalFilePath())
    return true;
  QFile input(from);
  QSaveFile output(to);
  if(!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly))
    return false;
  while(!input.atEnd())
  {
    const auto block = input.read(1024 * 1024);
    if(block.isEmpty() || output.write(block) != block.size())
      return false;
  }
  return output.commit();
}
}

bool MainWindow::saveProject(bool ask, bool collect)
{
  if(m_file_loading || m_folder_loading || (hasMissingMedia() && (ask || collect || m_project.isEmpty())))
  {
    QMessageBox::warning(this, tr("KRUMB project"),
      hasMissingMedia() ? tr("Relink the missing audio before saving a project with its files.")
                        : tr("Wait for the audio to finish loading before saving."));
    return false;
  }
  QString dir = m_project;
  if(ask || dir.isEmpty())
  {
    const auto suggested = m_project.isEmpty() ? QStringLiteral("Krumb.krumb")
        : QFileInfo(m_project).completeBaseName() + (collect ? QStringLiteral(" Collected.krumb") : QStringLiteral(".krumb"));
    dir = QFileDialog::getSaveFileName(this, collect ? tr("Collect files into a project") : tr("Save project"),
                                       suggested, tr("Krumb project (*.krumb)"));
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
  o["midi_mapping"] = m_map->toJson();
  o["history_seconds"] = m_history->currentData().toInt();
  o["history_frozen"] = m_history_frozen;
  o["audio_fx"] = m_fx_panel->state();

  if(!m_missing_file.isEmpty())
    o["file"] = root.relativeFilePath(m_missing_file);
  else if(m_lib->file && !m_lib->file->path.empty())
  {
    const QString rel = "sounds/" + QFileInfo(QString::fromStdString(m_lib->file->path)).fileName();
    copyTo(QString::fromStdString(m_lib->file->path), rel);
    o["file"] = rel;
  }
  if(!m_missing_capture.isEmpty())
    o["capture"] = root.relativeFilePath(m_missing_capture);
  else if(m_capture_raw)
  {
    const QString rel = "sounds/capture-" + m_capture_id + ".wav";
    if(!QFileInfo::exists(root.filePath(rel)) && !writeWave(*m_capture_raw, root.filePath(rel)))
      failed << rel;
    o["capture"] = rel;
  }
  if(!m_folder_paths.isEmpty())
  {
    root.mkpath("sounds/folder");
    QJsonArray files;
    QSet<QString> names;
    for(const auto& path : m_unavailable_folder_paths)
      if(root.relativeFilePath(path).startsWith("sounds/folder/"))
        names.insert(QFileInfo(path).fileName().toCaseFolded());
    for(const auto& path : m_folder_paths)
    {
      if(m_unavailable_folder_paths.contains(path))
      {
        files.append(root.relativeFilePath(path));
        continue;
      }
      const QFileInfo source(path);
      auto name = source.fileName();
      for(int i = 2; names.contains(name.toCaseFolded()); ++i)
        name = QStringLiteral("%1-%2.%3").arg(source.completeBaseName()).arg(i).arg(source.suffix());
      names.insert(name.toCaseFolded());
      const QString rel = "sounds/folder/" + name;
      copyTo(path, rel);
      files.append(rel);
    }
    o["folder"] = "sounds/folder";
    o["folder_files"] = files;
  }
  else if(!m_missing_folder.isEmpty())
    o["folder"] = root.relativeFilePath(m_missing_folder);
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
  // The mapping first: a project whose mapping is not right is refused before anything of it is taken
  if(o.contains("midi_mapping"))
  {
    QString why;
    if(!m_map->load(o["midi_mapping"].toObject(), &why))
    {
      QMessageBox::warning(this, "Krumb", tr("%1 cannot be read: its MIDI mapping %2").arg(dir, why));
      return;
    }
  }
  else
    m_map->clear();
  m_history->setCurrentIndex(std::max(0, m_history->findData(o["history_seconds"].toInt(10))));
  m_fx_panel->restore(o["audio_fx"].toObject());
  const auto values = o["values"].toObject();
  m_history_frozen = o["history_frozen"].toBool(false);
  for(const Def& d : defs)
    set(d.id, values.contains(d.address) ? values[d.address].toDouble(d.def) : d.def, From::Project);

  std::vector<pxs::core::tree::Preset> presets;
  for(const auto& v : o["presets"].toArray())
    presets.push_back(pxs::core::tree::Preset::fromJson(
        QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact).toStdString()));
  m_preset_playback.clear();
  m_presets->setPresets(presets);

  m_loader.invalidate();
  m_file_loading = m_folder_loading = false;
  m_missing_file.clear();
  m_missing_folder.clear();
  m_missing_capture.clear();
  m_folder_paths.clear();
  m_unavailable_folder_paths.clear();
  updateMediaStatus();
  m_input.stop();
  m_capture_raw.reset();
  m_capture_id.clear();
  m_lib = std::make_shared<Library>();
  setLibrary(m_lib);
  updateCapture();
  const QDir root(dir);
  if(o.contains("capture"))
  {
    const auto path = root.absoluteFilePath(o["capture"].toString());
    if(auto capture = readCaptureWave(path))
      acceptCapture(std::move(capture), false);
    else
      m_missing_capture = path;
  }
  if(o.contains("file"))
  {
    m_missing_file = root.absoluteFilePath(o["file"].toString());
    if(QFileInfo(m_missing_file).isFile())
      loadFile(m_missing_file, false);
  }
  if(o.contains("folder"))
  {
    const auto folder = root.absoluteFilePath(o["folder"].toString());
    for(const auto& entry : o["folder_files"].toArray())
      if(entry.isString() && !entry.toString().isEmpty())
        m_folder_paths << root.absoluteFilePath(entry.toString());
    if(!QDir(folder).exists())
      m_missing_folder = folder;
    for(const auto& path : m_folder_paths)
      if(!QFileInfo(path).isFile())
        m_unavailable_folder_paths << path;
    if(!m_folder_paths.isEmpty())
    {
      m_folder_loading = true;
      m_loader.loadPaths(folder, m_folder_paths, m_audio->rate(), false);
    }
    else if(m_missing_folder.isEmpty())
      loadFolder(folder, false);
  }
  updateMediaStatus();
  setProjectPath(dir);
}

// ------------------------------------------------------------ MIDI mapping
// The panel of the mappings: the controllers that drive controls, and the filters each one goes through (pxs's own editor)
QWidget* MainWindow::buildMidiPanel()
{
  auto* page = new QWidget;
  auto* v = new QVBoxLayout(page);
  v->setContentsMargins(8, 8, 8, 8);
  v->setSpacing(6);
  m_map_hint = new QLabel(tr("Click MIDI learn, then the control or value to map. Move a MIDI controller to assign it."));
  m_map_hint->setObjectName("caption");
  m_map_hint->setWordWrap(true);
  v->addWidget(m_map_hint);
  m_map_list = new QListWidget;
  v->addWidget(m_map_list);
  m_map_remove = new QPushButton(tr("Remove mapping"));
  m_map_remove->setEnabled(false);
  v->addWidget(m_map_remove);
  m_filters = new pxs::filterview::FilterEditor;
  v->addWidget(m_filters, 1);
  connect(m_map.get(), &MidiMap::changed, this, &MainWindow::refreshMidiList);
  connect(m_map.get(), &MidiMap::learnedAs, this, [this](quint64 id) {
    m_map_selected = id;
    refreshMidiList();
    endLearn();
    statusBar()->showMessage(tr("Mapped"), 4000);
  });
  connect(m_map_list, &QListWidget::currentRowChanged, this, [this](int) { showMidiSelection(); });
  connect(m_map_list, &QListWidget::itemChanged, this, [this](QListWidgetItem* it) {
    m_map->setEnabled(it->data(Qt::UserRole).toULongLong(), it->checkState() == Qt::Checked);
  });
  connect(m_map_remove, &QPushButton::clicked, this, [this] {
    if(auto* it = m_map_list->currentItem())
      m_map->remove(it->data(Qt::UserRole).toULongLong());
  });
  connect(m_filters, &pxs::filterview::FilterEditor::chainChanged, this,
      [this](const pxs::filterview::FilterChain& chain, bool) {
        if(m_map_selected)
          m_map->setChain(m_map_selected, chain);
      });
  connect(m_learn, &QPushButton::toggled, this, [this](bool on) {
    if(on)
    {
      m_help_shown = false;
      statusBar()->showMessage(m_map->hasInputs()
          ? tr("MIDI learn: click the control to drive (Esc cancels)")
          : tr("MIDI learn: connect a MIDI controller and click the control to drive."));
    }
    else
      endLearn();
  });
  refreshMidiList();
  return page;
}

void MainWindow::refreshMidiList()
{
  QSignalBlocker b(m_map_list);
  m_map_list->clear();
  int select = -1;
  for(const Interaction& it : m_map->list())
  {
    auto* item = new QListWidgetItem(QString("%1  →  %2").arg(it.label(), MidiMap::labelOf(it.param)));
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(it.enabled ? Qt::Checked : Qt::Unchecked);
    item->setData(Qt::UserRole, it.id);
    m_map_list->addItem(item);
    if(it.id == m_map_selected)
      select = m_map_list->count() - 1;
  }
  const int rowHeight = std::max(m_map_list->sizeHintForRow(0), m_map_list->fontMetrics().height() + 6);
  const int listHeight = std::max(1, m_map_list->count()) * rowHeight + 2 * m_map_list->frameWidth();
  m_map_list->setFixedHeight(std::min(96, listHeight));
  m_map_list->setCurrentRow(select);
  m_map_remove->setEnabled(select >= 0);
  m_map_selected = select >= 0 ? m_map_selected : 0;
  b.unblock();
  showMidiSelection();
}

void MainWindow::showMidiSelection()
{
  auto* item = m_map_list->currentItem();
  m_map_selected = item ? item->data(Qt::UserRole).toULongLong() : 0;
  m_map_remove->setEnabled(item);
  m_filters->setVisible(item);
  if(!item)
  {
    m_filters->clearSignal();
    return;
  }
  for(const Interaction& it : m_map->list())
    if(it.id == m_map_selected)
    {
      pxs::filterview::Signal sig;
      sig.title = it.label();
      sig.tooltip = tr("What the controller sends, from 0 to 1");
      sig.lo = 0;
      sig.hi = 1;
      sig.text = [](double v) { return QString::number(v, 'f', 2); };
      if(const auto id = MidiMap::controlOf(it.param))
        if(defs[*id].kind == Kind::Float)
        {
          sig.targetLo = defs[*id].min;
          sig.targetHi = defs[*id].max;
        }
      m_filters->setSignal(sig, it.filters);
      return;
    }
}

// The button arms the learning; the next click on a control says which one, the next controller moved is its controller
void MainWindow::armLearn(const QString& path)
{
  m_map->arm(path);
  const QString target = MidiMap::labelOf(path);
  statusBar()->showMessage(m_map->hasInputs() ? tr("Move a controller for %1…").arg(target)
                                              : tr("Waiting for a MIDI input for %1…").arg(target));
}

void MainWindow::endLearn()
{
  m_map->disarm();
  QSignalBlocker b(m_learn);
  m_learn->setChecked(false);
  statusBar()->clearMessage();
}

// ------------------------------------------------------- help and clicks
// No tooltips: what a control does is said at the left of the status bar while the pointer is over it
void MainWindow::showHelp(QWidget* under)
{
  QString text;
  for(QWidget* w = under; w && w->window() == this; w = w->parentWidget())
  {
    text = w->toolTip();
    if(!text.isEmpty())
      break;
  }
  if(!text.isEmpty())
  {
    statusBar()->showMessage(text.replace('\n', "  ·  "));
    m_help_shown = true;
  }
  else if(m_help_shown)
  {
    statusBar()->clearMessage();
    m_help_shown = false;
  }
}

bool MainWindow::eventFilter(QObject* obj, QEvent* e)
{
  if(obj == this && e->type() == QEvent::WindowDeactivate)
    releaseComputerKeys();
  switch(e->type())
  {
    case QEvent::ToolTip: return true;
    case QEvent::Enter:
      if(auto* w = qobject_cast<QWidget*>(obj); w && w->window() == this && !m_learn->isChecked())
        showHelp(w);
      break;
    case QEvent::Leave:
      if(auto* w = qobject_cast<QWidget*>(obj); w && w->window() == this && !m_learn->isChecked())
        showHelp(QApplication::widgetAt(QCursor::pos()));
      break;
    case QEvent::KeyPress:
      if(static_cast<QKeyEvent*>(e)->key() == Qt::Key_Escape)
      {
        if(m_learn->isChecked())
        {
          endLearn();
          statusBar()->showMessage(tr("MIDI learn cancelled"), 3000);
          return true;
        }
        if(auto* w = qobject_cast<QWidget*>(obj); w && (w == m_drawer || m_drawer->isAncestorOf(w)))
        {
          setDrawerOpen(1, false);
          return true;
        }
        if(auto* w = qobject_cast<QWidget*>(obj); w && (w == m_presets || m_presets->isAncestorOf(w)))
        {
          setDrawerOpen(0, false);
          return true;
        }
      }
      break;
    case QEvent::MouseButtonPress:
      // A click on the name of a control puts it back to its default (Alt: its spread)
      if(!m_learn->isChecked())
      {
        auto* me = static_cast<QMouseEvent*>(e);
        auto* label = qobject_cast<QLabel*>(obj);
        if(label && me->button() == Qt::LeftButton && label->window() == this)
        {
          int target = -1;
          for(int id = 0; id < Count && target < 0; id++)
            if(m_caption[id] == label)
              target = id;
          if(target < 0)
            if(auto* knob = qobject_cast<pxs::RangeKnob*>(label->parentWidget()))
              for(int id = 0; id < Count && target < 0; id++)
                if(m_widget[id] == knob)
                  target = id;
          if(target >= 0)
          {
            if(me->modifiers() & Qt::AltModifier)
              if(const P dev = deviationOf(P(target)); dev != Count)
                target = dev;
            set(P(target), defs[target].def, From::Mapping);
            return true;
          }
        }
      }
      if(m_learn->isChecked() && !m_map->armed())
      {
        auto* me = static_cast<QMouseEvent*>(e);
        auto* w = qobject_cast<QWidget*>(obj);
        if(me->button() != Qt::LeftButton || !w || w->window() != this || w == m_learn)
          break;
        QString path;
        for(QWidget* c = w; c && c != this && path.isEmpty(); c = c->parentWidget())
        {
          if(c == m_trigger)
            path = MidiMap::triggerPath();
          for(int id = 0; id < Count && path.isEmpty(); id++)
            if(m_widget[id] == c)
            {
              P target = P(id);
              const auto* dial = dynamic_cast<const ControlDial*>(c);
              if((me->modifiers() & Qt::AltModifier) || (dial && dial->isSpreadField(w)))
                if(const P dev = deviationOf(target); dev != Count)
                  target = dev;
              path = MidiMap::pathOf(target);
            }
        }
        if(!path.isEmpty())
        {
          armLearn(path);
          return true; // the click chooses, it does not move the control
        }
      }
      break;
    default: break;
  }
  return QMainWindow::eventFilter(obj, e);
}

QPixmap MainWindow::capture()
{
  return grab();
}

void MainWindow::openDock(const QString& which)
{
  setDrawerOpen(which == "fx" ? 2 : which == "midi" ? 1 : 0, true);
}
}
