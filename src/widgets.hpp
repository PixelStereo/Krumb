#pragma once
#include "host.hpp"
#include "spread.hpp"

#include <pxs/SurfaceWidget.h>

#include <QMenu>
#include <QMouseEvent>
#include <QLineEdit>
#include <QSlider>
#include <QStringList>
#include <QWidget>
#include <QElapsedTimer>
#include <span>
#include <bitset>
#include <memory>
#include <vector>

namespace app
{
//! The level of the output as a bar from -60 dB to full scale, with its scale below, the loudest
//! it has just been and a red end when it went past
// The buttons of the window, drawn by pxs-core-ui. Each keeps the small API of the Qt button it replaces.

// A button that stays down: the window's chips and switches. toggled() is the hand's, setChecked() is silent.
class SwitchButton : public pxs::coreui::ControlWidget<pxs::ui::Toggle>
{
  Q_OBJECT
public:
  explicit SwitchButton(const QString& text, QSize size, QWidget* parent = nullptr)
    : ControlWidget(parent)
  {
    setSizeHint(size);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    control().value.setRange(0, 1);
    control().value.whole = true;
    control().onEdit = [this](pxs::ui::Edit edit) {
      if(edit == pxs::ui::Edit::End)
        emit toggled(isChecked());
    };
    setText(text);
  }
  bool isChecked() const { return control().on(); }
  void setChecked(bool on)
  {
    control().value.setValue(on ? 1 : 0);
    update();
  }
  QString text() const { return QString::fromStdString(control().label); }
  void setText(const QString& text)
  {
    control().label = text.toStdString();
    setAccessibleName(text);
    update();
  }
signals:
  void toggled(bool on);
};

// A button that comes back up at once: clicked() when the hand has pressed it
class ActionButton : public pxs::coreui::ControlWidget<pxs::ui::Toggle>
{
  Q_OBJECT
public:
  explicit ActionButton(const QString& text, QSize size, QWidget* parent = nullptr)
    : ControlWidget(parent)
  {
    setSizeHint(size);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    control().value.setRange(0, 1);
    control().value.whole = true;
    control().onEdit = [this](pxs::ui::Edit edit) {
      if(edit != pxs::ui::Edit::End)
        return;
      control().value.setValue(0);
      update();
      emit clicked();
    };
    setText(text);
  }
  void setText(const QString& text)
  {
    control().label = text.toStdString();
    setAccessibleName(text);
    update();
  }
signals:
  void clicked();
};

// A pad that is down while it is held: pressed() when the hand goes down, released() when it lets go
class HoldButton : public pxs::coreui::ControlWidget<pxs::ui::PushButton>
{
  Q_OBJECT
public:
  explicit HoldButton(const QString& text, QSize size, QWidget* parent = nullptr)
    : ControlWidget(parent)
  {
    setSizeHint(size);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    control().label = text.toStdString();
    setAccessibleName(text);
    control().onEdit = [this](pxs::ui::Edit edit) {
      if(edit == pxs::ui::Edit::Begin)
        emit pressed();
      else if(edit == pxs::ui::Edit::End || edit == pxs::ui::Edit::Cancel)
        emit released();
    };
  }
signals:
  void pressed();
  void released();
};

// The current word, and a menu of the window's own under it
class MenuButton : public pxs::coreui::ControlWidget<pxs::ui::ChoiceMenu>
{
  Q_OBJECT
public:
  MenuButton(const QString& text, QSize size, QMenu* menu, QWidget* parent = nullptr)
    : ControlWidget(parent)
  {
    setSizeHint(size);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    control().choices = {text.toStdString()};
    control().value.setRange(0, 0);
    control().onRequest = [this, menu](pxs::ui::Request) {
      menu->popup(mapToGlobal(QPoint(0, height())));
    };
    setAccessibleName(text);
  }
  void setText(const QString& text)
  {
    control().choices = {text.toStdString()};
    update();
  }
};

class LevelMeter : public QWidget
{
  Q_OBJECT
public:
  explicit LevelMeter(QWidget* parent = nullptr);
  QSize minimumSizeHint() const override { return {160, 26}; }
  void setLevels(Host& host, int channels);
  void setLevels(std::span<const float> peaks, unsigned ticks = 1);
  QSize sizeHint() const override { return {240, 26}; }

protected:
  void paintEvent(QPaintEvent*) override;

private:
  struct Meter { float level{}, hold{}; int clip{}; };
  std::array<Meter, Host::meteredOutputs> m_levels{};
  int m_channels{};
};

class OutputRoutingView final : public QSlider
{
public:
  explicit OutputRoutingView(QWidget* parent = nullptr);
  double position() const { return double(value()) / maximum(); }
  void setPosition(double position);
  void setRouting(int channels, int routedChannels, Granola::Grain::Pan pan,
                  std::span<const float> peaks, unsigned ticks, bool manual, bool editable);

protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void keyPressEvent(QKeyEvent*) override;
  void wheelEvent(QWheelEvent* event) override { event->ignore(); }

private:
  void pick(double x);
  int m_channels{1}, m_routed_channels{1};
  bool m_manual{}, m_editable{};
  Granola::Grain::Pan m_pan;
  std::array<float, Host::meteredOutputs> m_peaks{};
};

//! The complete MIDI note range, playable with the mouse.
class KeyboardStrip : public QWidget
{
  Q_OBJECT
public:
  static constexpr int first = 0, last = 127;
  explicit KeyboardStrip(QWidget* parent = nullptr) : QWidget(parent) { setFixedHeight(54); setMinimumWidth(450); }
  void setHeld(int note, bool on);
  QSize sizeHint() const override { return {850, 54}; }
signals:
  void pressed(int note);
  void released(int note);

protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void mouseReleaseEvent(QMouseEvent*) override;

private:
  QRectF keyRect(int note) const;
  int noteAt(QPointF p) const;
  void press(int note);
  std::bitset<128> m_held;
  int m_down{-1};
};

//! The sound, its region and the window of the grains, as Granola's own panel
//! draws them
class WaveformView : public QWidget
{
  Q_OBJECT
public:
  explicit WaveformView(Host& host, QWidget* parent = nullptr);
  void setSound(std::shared_ptr<Sound> sound);
  bool hasLiveInput() const { return bool(m_live); }
  void setLive(std::shared_ptr<Granola::LiveAudio> live, int seconds);
  void sync();
  //! What is being read, over the sound, with how far it is (0 to 1); empty: nothing
  void setLoading(const QString& what, double progress = 0.);
  QSize sizeHint() const override { return {900, 135}; }
signals:
  void valueEdited(int param, double value);

protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void mouseReleaseEvent(QMouseEvent*) override { m_drag = Drag::None; }
  void leaveEvent(QEvent*) override
  {
    m_hover = -1;
    update();
  }
  void resizeEvent(QResizeEvent*) override { rebuild(); }

private:
  void rebuild();
  void updateGrains();
  std::size_t sourceFrames() const;
  double sourceRate() const;
  int sourceChannels() const;
  double regionLo() const;
  double regionLen() const;
  double keepFactor() const;
  double partOfRegion() const; // what a grain reads, a part of the region
  double shownPos() const;
  SpreadSettings spreadSettings() const;
  double xOfRegion(double rel) const { return rel * 0 + (regionLo() + rel * regionLen()) * width(); }
  enum class Drag { None, Start, End, Position, Duration } m_drag{Drag::None};

  Host& m_host;
  double m_hover{-1}; // x of the cursor over the sound
  std::shared_ptr<Sound> m_sound;
  std::shared_ptr<Granola::LiveAudio> m_live;
  int m_live_seconds{10};
  uint64_t m_live_end{};
  std::size_t m_live_frames{};
  int m_live_refresh{};
  struct VisualGrain
  {
    uint32_t id;
    Granola::Grain::ReadPath path;
    uint64_t firstFrame;
    double birth, seconds, lastSeen, audioProgress;
  };
  QElapsedTimer m_animation;
  double m_last_animation_frame{};
  std::vector<VisualGrain> m_grains;
  std::vector<std::vector<float>> m_lo, m_hi; // per channel, per pixel column
  GrainSpread m_spread;                            // where the grains start, end and read
  SpreadSettings m_spread_key;
  int m_spread_bins{0};
  bool m_spread_known{false};
  // All but the moving grains, painted again only when it changes
  QPixmap m_base;
  double m_base_start{}, m_base_end{};
  bool m_base_timed{false}, m_base_stale{true};
  QString m_loading;
  double m_loading_progress{};
};

//! The window of a grain, from the shape the processor plays; click or drag on
//! it to set its tilt (x) and sharpness (y)
class WindowView : public QWidget
{
  Q_OBJECT
public:
  explicit WindowView(QWidget* parent = nullptr) : QWidget(parent) { setMinimumHeight(80); }
  void set(int shape, double x, double y);
  QSize sizeHint() const override { return {220, 130}; }
signals:
  void edited(double x, double y);

protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent* e) override { pick(e->position()); }
  void mouseMoveEvent(QMouseEvent* e) override { pick(e->position()); }

private:
  void pick(QPointF p);
  int m_shape{0};
  double m_x{0.5}, m_y{0.05};
};
}
