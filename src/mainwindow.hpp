#pragma once
#include "audio.hpp"
#include "belaremote.hpp"
#include "host.hpp"
#include "widgets.hpp"

#include <pxs/Midi.h>
#include <pxs/OscService.h>
#include <pxs/PresetView.h>
#include <pxs/core/tree/tree.h>

#include <QComboBox>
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

namespace app
{
class MainWindow : public QMainWindow
{
  Q_OBJECT
public:
  MainWindow();
  ~MainWindow() override;
  void openPath(const QString& path); // a sound, a folder of sounds or a project
  void saveTo(const QString& dir) { m_project = dir; saveProject(false); }

protected:
  void dragEnterEvent(QDragEnterEvent*) override;
  void dropEvent(QDropEvent*) override;
  void keyPressEvent(QKeyEvent*) override;
  void keyReleaseEvent(QKeyEvent*) override;
  void closeEvent(QCloseEvent*) override;

private:
  enum class From { Panel, Osc, Project };
  void build();
  void declare();
  void set(P id, double value, From from);
  void connectBela();
  void setBelaMode(bool active);
  void syncRemote();
  void refreshSoundList();
  double value(P id) const;
  void trigger();
  void startAudio();
  void audioSettings();
  void openMidi();

  void chooseFile();
  void chooseFolder();
  void loadFile(const QString& path);
  void loadFolder(const QString& dir, bool select = true); // select: switches Source to Folder
  void setLibrary(std::shared_ptr<Library> lib);
  void showSound();
  void showPeak();
  void updateEnabled();
  void reloadSounds();

  void newProject();
  void openProject();
  bool saveProject(bool ask);
  void readProject(const QString& dir);
  void setProjectPath(const QString& dir);
  void note(int n, int velocity); // velocity 0: off; this thread

  BelaRemote m_remote{this};
  std::atomic_bool m_forward_midi{false};
  QAction* m_connect_bela{};
  QAction* m_use_local{};
  QAction* m_file_menu{};
  QAction* m_audio_settings_action{};
  QAction* m_preset_action{};
  QPushButton* m_open_file{};
  QPushButton* m_open_folder{};
  QPushButton* m_preset_button{};
  Host m_host;
  std::unique_ptr<AudioOutput> m_audio;
  AudioSettings m_audio_settings;
  QString m_midi_name;
  std::unique_ptr<pxs::midi::Input> m_midi;
  SoundLoader m_loader;
  pxs::core::tree::Tree m_tree;
  std::unique_ptr<pxs::OscService> m_osc;
  std::shared_ptr<Library> m_lib = std::make_shared<Library>();
  QString m_project;

  WaveformView* m_wave{};
  WindowView* m_window{};
  QComboBox* m_files{};
  QLabel* m_status{};
  QLabel* m_osc_status{};
  pxs::presetview::PresetView* m_presets{};
  QTimer m_timer;
  std::array<std::function<void(double)>, Count> m_refresh;
  QString m_quiet_folder; // a folder being read back (a project, a new rate): it does not switch Source
  std::shared_ptr<Sound> m_shown;
  std::array<QWidget*, Count> m_widget{}; // what draws each control, and its caption
  std::array<QWidget*, Count> m_caption{};
  LevelMeter* m_meter{};
  KeyboardStrip* m_keys{};
  QLabel* m_voices{};
  float m_peak_hold{0.f}, m_peak_top{0.f};
  int m_clip_ticks{0};
};
}
