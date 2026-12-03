#pragma once
#include "audio.hpp"
#include "host.hpp"
#include "widgets.hpp"

#include <pxs/Midi.h>
#include <pxs/OscService.h>
#include <pxs/PresetView.h>
#include <pxs/core/tree/tree.h>

#include <QComboBox>
#include <QLabel>
#include <QMainWindow>
#include <QTimer>
#include <array>
#include <functional>
#include <memory>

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
  void startAudio();
  void audioSettings();
  void openMidi();

  void chooseFile();
  void chooseFolder();
  void loadFile(const QString& path);
  void loadFolder(const QString& dir);
  void setLibrary(std::shared_ptr<Library> lib);
  void showSound();
  void reloadSounds();

  void newProject();
  void openProject();
  bool saveProject(bool ask);
  void readProject(const QString& dir);
  void setProjectPath(const QString& dir);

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
  bool m_loading_project{false};
};
}
