#pragma once
#include <pxs/SurfaceWidget.h>
#include "audio.hpp"
#include "belaremote.hpp"
#include "host.hpp"
#include "midimap.hpp"
#include "widgets.hpp"

#include <pxs/FilterEditor.h>
#include <pxs/Midi.h>
#include <pxs/App.h>
#include <pxs/PresetView.h>
#include <pxs/core/tree/model.h>
#include <pxs/core/tree/preset.h>

#include <QComboBox>
#include <QElapsedTimer>
#include <QListWidget>
#include <QJsonValue>
#include <map>
#include <QMenu>
#include <QMutex>
#include <QPushButton>
#include <QToolButton>
#include <QLabel>
#include <QWidget>
#include <QMainWindow>
#include <QTimer>
#include <array>
#include <atomic>
#include <functional>
#include <memory>

class QAction;
class QPushButton;
class QTabWidget;
namespace pxs
{
class AppMenu;
}
class QGridLayout;

namespace app
{
class FxPanel;

class MainWindow : public QMainWindow, private pxs::presetview::PresetHost
{
  Q_OBJECT
public:
  MainWindow();
  ~MainWindow() override;
  void openPath(const QString& path); // a sound, a folder of sounds or a project
  void saveTo(const QString& dir) { m_project = dir; saveProject(false); }
  void openDock(const QString& which); // "presets" or "midi", as the buttons do
  QPixmap capture();
  int centralWidth() const { return m_controls->width(); }

protected:
  void dragEnterEvent(QDragEnterEvent*) override;
  void dropEvent(QDropEvent*) override;
  void releaseComputerKeys();
  void keyPressEvent(QKeyEvent*) override;
  void keyReleaseEvent(QKeyEvent*) override;
  bool eventFilter(QObject*, QEvent*) override;
  void closeEvent(QCloseEvent*) override;

private:
  enum class From { Panel, Osc, Project, Mapping };
  void build();
  std::vector<std::pair<QString, QString>> scopes() const override;
  QString presetValueLabel(const std::string& path, const std::string& value) const override;
  void declare();
  void syncParameterTree();
  void queueParameterSync();
  bool recallPreset(int index);
  void set(P id, double value, From from);
  void connectBela();
  void setBelaMode(bool active);
  void syncRemote();
  void refreshSoundList();
  double value(P id) const;
  void trigger();
  void startAudio();
  void applicationSettings();
  void armInput(bool on);
  void updateCapture();
  void acceptCapture(std::shared_ptr<Sound> sound, bool select = true);
  void finishCapture();
  void exportCapture();
  void openMidi();
  void fillPresetMenu();
  QWidget* buildMidiPanel();
  void refreshMidiList();
  void showMidiSelection();
  void armLearn(const QString& path);
  void endLearn();
  void showHelp(QWidget* under);
  void setDrawerOpen(int tab, bool on);
  void syncDrawerButtons();
  void onMidiEvent(const InteractionEvent& e); // the port's thread

  void chooseFile();
  void chooseFolder();
  void loadFile(const QString& path, bool select = true);
  void loadFolder(const QString& dir, bool select = true); // select: switches Source to Folder
  void setLibrary(std::shared_ptr<Library> lib);
  void showSound();
  void grainsByTime(double seconds); // for a long sound just chosen
  void showPeak();
  void showOutputRouting(std::span<const float> peaks, unsigned ticks = 1);
  void updateEnabled();
  void reloadSounds();

  void newProject();
  void openProject();
  bool saveProject(bool ask, bool collect = false);
  void readProject(const QString& dir);
  void relinkMissing();
  void updateMediaStatus();
  bool hasMissingMedia() const;
  void setProjectPath(const QString& dir);
  void note(int n, int velocity); // velocity 0: off; this thread

  pxs::App m_app{"Krumb"}; // the tree, the network (OSC, OSCQuery, mDNS) and the loop that runs them: first, the rest uses them
  BelaRemote m_remote{m_app.core().loop(), this};
  std::atomic_bool m_forward_midi{false};
  QAction* m_connect_bela{};
  QAction* m_use_local{};
  pxs::AppMenu* m_menu{};
  QAction* m_file_menu{};
  QAction* m_relink_media{};
  QAction* m_computer_keyboard_action{};
  QAction* m_library_action{};
  Host m_host;
  std::unique_ptr<AudioOutput> m_audio;
  AudioSettings m_audio_settings;
  AudioInput m_input;
  std::shared_ptr<Sound> m_capture_raw;
  QString m_capture_id;
  QAction* m_arm_input_action{};
  QAction* m_export_capture{};
  QWidget* m_capture_strip{};
  SwitchButton* m_arm_input{};
  SwitchButton* m_freeze{};
  SwitchButton* m_record{};
  ActionButton* m_save_capture_button{};
  QComboBox* m_history{};
  QLabel* m_input_status{};
  pxs::coreui::ControlWidget<pxs::ui::Meter>* m_input_level{};
  bool m_requesting_input{};
  bool m_history_frozen{};
  QString m_midi_name;
  QMutex m_midi_lock;
  std::unique_ptr<MidiMap> m_map;
  SoundLoader m_loader;
  pxs::core::tree::Tree& m_tree{m_app.tree()};
  std::shared_ptr<Library> m_lib = std::make_shared<Library>();
  QString m_project;
  QString m_missing_file, m_missing_folder, m_missing_capture;
  QStringList m_folder_paths, m_unavailable_folder_paths;
  bool m_file_loading{}, m_folder_loading{};

  WaveformView* m_wave{};
  WindowView* m_window{};
  QComboBox* m_files{};
  QLabel* m_status{};
  QLabel* m_osc_status{};
  pxs::presetview::PresetView* m_presets{};
  int m_preset_height{300};
  int m_compact_height{};
  bool m_parameter_sync_pending{};
  std::map<std::string, QJsonValue> m_dynamic_parameters;
  pxs::core::tree::PresetPlayback m_preset_playback;
  QTimer m_timer;
  std::array<std::function<void(double)>, Count> m_refresh;
  std::shared_ptr<Sound> m_shown;
  std::array<QWidget*, Count> m_widget{}; // what draws each control, and its caption
  std::array<QWidget*, Count> m_caption{};
  LevelMeter* m_meter{};
  OutputRoutingView* m_output_routing{};
  QLabel* m_output_routing_label{};
  KeyboardStrip* m_keys{};
  QLabel* m_voices{};
  MenuButton* m_preset_button{};
  QMenu* m_preset_menu{};
  SwitchButton* m_learn{};
  SwitchButton* m_library_chip{};
  SwitchButton* m_map_chip{};
  SwitchButton* m_fx_chip{};
  FxPanel* m_fx_panel{};
  HoldButton* m_trigger{};
  QGridLayout* m_content{};
  QWidget* m_controls{};
  QWidget* m_drawer{};
  QTabWidget* m_drawer_tabs{};
  bool m_drawer_expanded{};
  QElapsedTimer m_tick;
  QListWidget* m_map_list{};
  QLabel* m_map_hint{};
  ActionButton* m_map_remove{};
  pxs::filterview::FilterEditor* m_filters{};
  quint64 m_map_selected{0};
  std::array<bool, 128> m_computer_notes{};
  bool m_computer_keyboard{true};
  bool m_help_shown{false};
};
}
