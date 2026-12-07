#include "widgets.hpp"

#include "Window.hpp"

#include <Fields.h>
#include <pxs/Theme.h>

#include <QFontMetrics>
#include <QIntValidator>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

namespace app
{
// ---------------------------------------------------------------- ChoiceField
namespace
{
constexpr int arrow_w = 16;
constexpr int drag_step = 28; // pixels sideways for one choice
}

ChoiceField::ChoiceField(const QStringList& items, QWidget* parent)
    : QWidget{parent}
    , m_items{items}
{
  setFocusPolicy(Qt::StrongFocus);
  setCursor(Qt::SizeHorCursor);
  setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void ChoiceField::setIndex(int i)
{
  i = std::clamp(i, 0, std::max(int(m_items.size()) - 1, 0));
  if(i != m_index)
  {
    m_index = i;
    update();
  }
}

QSize ChoiceField::minimumSizeHint() const
{
  return {2 * arrow_w + 24, fontMetrics().height() + 8};
}

QSize ChoiceField::sizeHint() const
{
  int w = 0;
  const QFontMetrics fm = fontMetrics();
  for(const auto& s : m_items)
    w = std::max(w, fm.horizontalAdvance(s));
  return {w + 2 * arrow_w + 12, fm.height() + 8};
}

void ChoiceField::pick(int i)
{
  i = std::clamp(i, 0, std::max(int(m_items.size()) - 1, 0));
  if(i == m_index)
    return;
  m_index = i;
  update();
  emit activated(i);
}

void ChoiceField::step(int by) { pick(m_index + by); }

void ChoiceField::paintEvent(QPaintEvent*)
{
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setOpacity(isEnabled() ? 1. : 0.4);
  const auto pal = pxs::current();
  const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
  p.setPen(QPen(hasFocus() ? pal.link : pal.light, 1));
  p.setBrush(pal.base);
  p.drawRoundedRect(r, 4, 4);

  const auto chevron = [&](double cx, int dir, bool on) {
    const double cy = r.center().y();
    QPainterPath path;
    path.moveTo(cx - 2 * dir, cy - 4);
    path.lineTo(cx + 2 * dir, cy);
    path.lineTo(cx - 2 * dir, cy + 4);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(on ? pal.text : pal.placeholder, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path);
  };
  const int last = int(m_items.size()) - 1;
  chevron(arrow_w / 2., -1, m_index > 0);
  chevron(width() - arrow_w / 2., 1, m_index < last);

  p.setPen(isEnabled() ? pal.text : pal.placeholder);
  const QRect text = rect().adjusted(arrow_w, 0, -arrow_w, 0);
  p.drawText(text, Qt::AlignCenter, fontMetrics().elidedText(m_items.value(m_index), Qt::ElideRight, text.width()));
}

void ChoiceField::mousePressEvent(QMouseEvent* e)
{
  setFocus();
  if(e->button() == Qt::RightButton)
  {
    QMenu menu;
    for(int i = 0; i < m_items.size(); i++)
    {
      auto* a = menu.addAction(m_items[i]);
      a->setCheckable(true);
      a->setChecked(i == m_index);
      connect(a, &QAction::triggered, this, [this, i] { pick(i); });
    }
    menu.exec(e->globalPosition().toPoint());
    return;
  }
  if(e->button() != Qt::LeftButton)
    return;
  m_press = e->position();
  m_press_index = m_index;
  m_dragged = false;
}

void ChoiceField::mouseMoveEvent(QMouseEvent* e)
{
  if(!(e->buttons() & Qt::LeftButton))
    return;
  const double dx = e->position().x() - m_press.x();
  if(std::abs(dx) > 4)
    m_dragged = true;
  if(m_dragged)
    pick(m_press_index + int(std::round(dx / drag_step)));
}

void ChoiceField::mouseReleaseEvent(QMouseEvent* e)
{
  if(e->button() != Qt::LeftButton || m_dragged)
    return;
  // A click: the arrows go one way or the other, the middle goes on (round to the first at the end)
  const double x = e->position().x();
  if(x < arrow_w)
    step(-1);
  else if(x > width() - arrow_w)
    step(1);
  else
    pick(m_index + 1 >= m_items.size() ? 0 : m_index + 1);
}

void ChoiceField::wheelEvent(QWheelEvent* e)
{
  m_wheel += e->angleDelta().y() + e->angleDelta().x();
  while(m_wheel >= 120)
    m_wheel -= 120, step(-1);
  while(m_wheel <= -120)
    m_wheel += 120, step(1);
  e->accept();
}

void ChoiceField::keyPressEvent(QKeyEvent* e)
{
  switch(e->key())
  {
    case Qt::Key_Left:
    case Qt::Key_Down: step(-1); break;
    case Qt::Key_Right:
    case Qt::Key_Up: step(1); break;
    case Qt::Key_Home: pick(0); break;
    case Qt::Key_End: pick(int(m_items.size()) - 1); break;
    default: QWidget::keyPressEvent(e);
  }
}

// ---------------------------------------------------------------- LevelMeter
OutputRoutingView::OutputRoutingView(QWidget* parent) : QSlider(Qt::Horizontal, parent)
{
  setRange(0, 10000);
  setSingleStep(100);
  setPageStep(1000);
  setFixedHeight(35);
  setAccessibleName(tr("Output position"));
  setToolTip(tr("Filled bars show the grain's route. White lines show measured output peaks. "
                "In Manual mode, click or drag to place new grains among the outputs."));
}

void OutputRoutingView::setPosition(double position)
{
  const QSignalBlocker blocker(this);
  setValue(int(std::lround(position * maximum())));
}

void OutputRoutingView::setRouting(int channels, int routedChannels, Granola::Grain::Pan pan,
                                  std::span<const float> peaks, unsigned ticks, bool manual, bool editable)
{
  m_channels = std::clamp(channels, 1, Host::meteredOutputs);
  m_routed_channels = std::clamp(routedChannels, 1, m_channels);
  m_pan = pan;
  m_manual = manual;
  m_editable = editable && m_routed_channels > 1;
  setMinimumWidth(m_channels * 21);
  setFocusPolicy(m_editable ? Qt::StrongFocus : Qt::NoFocus);
  setCursor(m_editable ? Qt::PointingHandCursor : Qt::ArrowCursor);
  const float decay = std::pow(0.90f, float(ticks));
  for(int channel = 0; channel < Host::meteredOutputs; ++channel)
    m_peaks[channel] = channel < int(peaks.size()) ? std::max(peaks[channel], m_peaks[channel] * decay) : 0.f;
  update();
}

void OutputRoutingView::paintEvent(QPaintEvent*)
{
  QPainter p(this);
  const auto pal = pxs::current();
  const double cell = double(width()) / m_channels;
  for(int channel = 0; channel < m_channels; ++channel)
  {
    const QRectF slot(cell * channel + 2., 7., cell - 4., 15.);
    p.fillRect(slot, pal.dark);
    if(channel < m_routed_channels)
    {
      const auto weight = std::clamp(m_pan.weight(channel), 0.f, 1.f);
      const double fill = slot.height() * weight;
      p.fillRect(QRectF(slot.left(), slot.bottom() - fill, slot.width(), fill), pal.link);
    }
    if(m_peaks[channel] > 0.001f)
    {
      const double level = std::clamp(1. + std::log10(double(m_peaks[channel])) / 3., 0., 1.);
      const double y = slot.bottom() - level * slot.height();
      p.setPen(m_peaks[channel] > 1.f ? pal.bad : pal.text);
      p.drawLine(QPointF(slot.left(), y), QPointF(slot.right(), y));
    }
    p.setPen(pal.muted);
    p.drawText(QRectF(cell * channel, 22., cell, 13.), Qt::AlignCenter, QString::number(channel + 1));
  }
  if(m_manual)
  {
    const double x = cell * (0.5 + position() * (m_routed_channels - 1));
    p.setPen(QPen(pal.secondaryAccent, 2));
    p.drawLine(QPointF(x, 1.), QPointF(x, 7.));
  }
  if(hasFocus())
  {
    p.setPen(pal.link);
    p.drawRect(rect().adjusted(0, 0, -1, -1));
  }
}

void OutputRoutingView::pick(double x)
{
  const double channel = x * m_channels / width() - 0.5;
  setValue(int(std::lround(std::clamp(channel / (m_routed_channels - 1), 0., 1.) * maximum())));
}

void OutputRoutingView::mousePressEvent(QMouseEvent* event)
{
  if(m_editable && event->button() == Qt::LeftButton)
  {
    setFocus(Qt::MouseFocusReason);
    pick(event->position().x());
    event->accept();
  }
  else
    event->ignore();
}

void OutputRoutingView::mouseMoveEvent(QMouseEvent* event)
{
  if(m_editable && (event->buttons() & Qt::LeftButton))
    pick(event->position().x());
}

void OutputRoutingView::keyPressEvent(QKeyEvent* event)
{
  if(m_editable)
    QSlider::keyPressEvent(event);
  else
    event->ignore();
}

LevelMeter::LevelMeter(QWidget* parent) : QWidget{parent}
{
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  setFixedHeight(26);
}

void LevelMeter::setLevels(Host& host, int channels)
{
  std::array<float, Host::meteredOutputs> peaks;
  for(int channel = 0; channel < Host::meteredOutputs; ++channel)
    peaks[channel] = host.takeOutputPeak(channel);
  setLevels(std::span(peaks).first(std::clamp(channels, 0, Host::meteredOutputs)));
}

void LevelMeter::setLevels(std::span<const float> peaks, unsigned ticks)
{
  m_channels = std::min(int(peaks.size()), Host::meteredOutputs);
  for(int channel = 0; channel < Host::meteredOutputs; ++channel)
  {
    auto& meter = m_levels[channel];
    if(channel >= m_channels)
      meter = {};
    else
    {
      const float peak = peaks[channel];
      meter.level = std::max(peak, meter.level * std::pow(0.93f, float(ticks)));
      meter.hold = std::max(peak, meter.hold * std::pow(0.985f, float(ticks)));
      meter.clip = peak > 1.f ? 45 : std::max(0, meter.clip - int(ticks));
    }
  }
  update();
}

void LevelMeter::paintEvent(QPaintEvent*)
{
  if(m_channels == 0)
    return;

  QPainter p(this);
  const auto pal = pxs::current();
  const double cell = double(width()) / m_channels;
  const bool showNumbers = cell >= 15.;
  const double barHeight = showNumbers ? 14. : height() - 2.;
  const auto fraction = [](float level) {
    return std::clamp((20. * std::log10(std::max(double(level), 0.001)) + 60.) / 60., 0., 1.);
  };
  p.setFont(QFont(font().family(), 8));
  if(m_channels <= 2)
  {
    const double row = double(height()) / m_channels;
    for(int channel = 0; channel < m_channels; ++channel)
    {
      const auto& meter = m_levels[channel];
      const QRectF slot(20., channel * row + 2., std::max(1., width() - 21.), row - 4.);
      p.setPen(pal.muted);
      p.drawText(QRectF(0., channel * row, 16., row), Qt::AlignVCenter | Qt::AlignRight,
                 QString::number(channel + 1));
      p.fillRect(slot, pal.dark);
      QLinearGradient gradient(slot.left(), 0., slot.right(), 0.);
      gradient.setColorAt(0., pal.ok);
      gradient.setColorAt(0.82, pal.ok);
      gradient.setColorAt(1., pal.warn);
      p.fillRect(QRectF(slot.left(), slot.top(), slot.width() * fraction(meter.level), slot.height()), gradient);
      if(meter.hold > 0.001f)
      {
        const double x = slot.left() + slot.width() * fraction(meter.hold);
        p.setPen(pal.text);
        p.drawLine(QPointF(x, slot.top()), QPointF(x, slot.bottom()));
      }
      if(meter.clip)
        p.fillRect(QRectF(slot.right() - 5., slot.top(), 5., slot.height()), pal.bad);
    }
    return;
  }
  for(int channel = 0; channel < m_channels; ++channel)
  {
    const auto& meter = m_levels[channel];
    const QRectF slot(channel * cell + 1., 1., std::max(1., cell - 2.), barHeight);
    p.fillRect(slot, pal.dark);
    const double filled = barHeight * fraction(meter.level);
    p.fillRect(QRectF(slot.left(), slot.bottom() - filled, slot.width(), filled),
               meter.clip ? pal.bad : meter.level > 0.75f ? pal.warn : pal.ok);
    if(meter.hold > 0.001f)
    {
      const double y = slot.bottom() - barHeight * fraction(meter.hold);
      p.setPen(pal.text);
      p.drawLine(QPointF(slot.left(), y), QPointF(slot.right(), y));
    }
    if(showNumbers)
    {
      p.setPen(pal.muted);
      p.drawText(QRectF(channel * cell, barHeight + 1., cell, height() - barHeight - 1.),
                 Qt::AlignCenter, QString::number(channel + 1));
    }
  }
}

// ---------------------------------------------------------------- NumberBox
NumberBox::NumberBox(double min, double max, double def, bool compact, QWidget* parent)
    : QWidget(parent), m_min{min}, m_max{max}, m_def{def}, m_value{def}, m_compact{compact}
{
  setCursor(Qt::SizeVerCursor);
  setFocusPolicy(Qt::StrongFocus);
  setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

QSize NumberBox::sizeHint() const { return m_compact ? QSize(56, 26) : QSize(62, 42); }

void NumberBox::setValue(double v)
{
  v = std::clamp(std::round(v), m_min, m_max);
  if(v != m_value)
  {
    m_value = v;
    update();
  }
}

void NumberBox::commit(double v)
{
  v = std::clamp(std::round(v), m_min, m_max);
  if(v != m_value)
  {
    m_value = v;
    update();
    emit edited(v);
  }
}

void NumberBox::paintEvent(QPaintEvent*)
{
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setOpacity(isEnabled() ? 1. : 0.4);
  const auto pal = pxs::current();
  const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
  p.setPen(QPen(hasFocus() ? pal.link : pal.light, 1));
  p.setBrush(pal.dark);
  p.drawRoundedRect(r, 6, 6);
  if(m_edit)
    return;
  QFont f = font();
  f.setPointSizeF(f.pointSizeF() * (m_compact ? 1.0 : 1.4));
  f.setWeight(m_compact ? QFont::Normal : QFont::DemiBold);
  p.setFont(f);
  p.setPen(pal.text);
  p.drawText(r, Qt::AlignCenter, QString::number(int(m_value)));
}

void NumberBox::mousePressEvent(QMouseEvent* e)
{
  setFocus();
  m_press = e->position();
  m_press_value = m_value;
}
void NumberBox::mouseMoveEvent(QMouseEvent* e)
{
  if(!(e->buttons() & Qt::LeftButton) || m_edit)
    return;
  const double per_px = std::max((m_max - m_min) / 240., 1. / 6.) * ((e->modifiers() & Qt::ShiftModifier) ? 0.1 : 1.);
  commit(m_press_value + (m_press.y() - e->position().y()) * per_px);
}
void NumberBox::mouseDoubleClickEvent(QMouseEvent*) { edit(); }
void NumberBox::wheelEvent(QWheelEvent* e)
{
  m_wheel += e->angleDelta().y();
  while(m_wheel >= 120)
    m_wheel -= 120, commit(m_value + 1);
  while(m_wheel <= -120)
    m_wheel += 120, commit(m_value - 1);
  e->accept();
}
void NumberBox::keyPressEvent(QKeyEvent* e)
{
  switch(e->key())
  {
    case Qt::Key_Up:
    case Qt::Key_Right: commit(m_value + 1); break;
    case Qt::Key_Down:
    case Qt::Key_Left: commit(m_value - 1); break;
    case Qt::Key_Return:
    case Qt::Key_Enter: edit(); break;
    default: QWidget::keyPressEvent(e);
  }
}
void NumberBox::resizeEvent(QResizeEvent*)
{
  if(m_edit)
    m_edit->setGeometry(rect().adjusted(3, 3, -3, -3));
}

void NumberBox::edit()
{
  if(m_edit)
    return;
  m_edit = new QLineEdit(QString::number(int(m_value)), this);
  m_edit->setObjectName("numedit");
  m_edit->setAlignment(Qt::AlignCenter);
  m_edit->setValidator(new QIntValidator(int(m_min), int(m_max), m_edit));
  m_edit->setGeometry(rect().adjusted(3, 3, -3, -3));
  m_edit->show();
  m_edit->setFocus();
  m_edit->selectAll();
  const auto done = [this] {
    if(!m_edit)
      return;
    auto* e = std::exchange(m_edit, nullptr);
    commit(e->text().toDouble());
    e->deleteLater();
    update();
  };
  connect(m_edit, &QLineEdit::editingFinished, this, done);
}

// ------------------------------------------------------------- KeyboardStrip
namespace
{
constexpr bool isBlack(int note)
{
  const int n = note % 12;
  return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
}

constexpr int whiteIndex(int note)
{
  constexpr std::array before{0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6};
  return (note / 12) * 7 + before[note % 12];
}

constexpr int octaveLabelHeight = 13;
}

QRectF KeyboardStrip::keyRect(int note) const
{
  const double kw = double(width()) / whiteIndex(last + 1);
  const double keyHeight = height() - octaveLabelHeight;
  const double x = whiteIndex(note) * kw;
  if(!isBlack(note))
    return QRectF(x, 0, kw, keyHeight);
  const double bw = kw * 0.62;
  return QRectF(x - bw / 2, 0, bw, keyHeight * 0.62);
}

int KeyboardStrip::noteAt(QPointF p) const
{
  for(int pass = 0; pass < 2; pass++)
    for(int n = first; n <= last; n++)
      if(isBlack(n) == (pass == 0) && keyRect(n).contains(p))
        return n;
  return -1;
}

void KeyboardStrip::setHeld(int note, bool on)
{
  if(note < first || note > last || m_held[note] == on)
    return;
  m_held[note] = on;
  update();
}

void KeyboardStrip::paintEvent(QPaintEvent*)
{
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setOpacity(isEnabled() ? 1. : 0.4);
  const auto pal = pxs::current();
  for(int pass = 0; pass < 2; pass++)
    for(int n = first; n <= last; n++)
    {
      if(isBlack(n) != (pass == 1))
        continue;
      const QRectF r = keyRect(n).adjusted(0.35, 0.35, -0.35, -0.35);
      p.setPen(QPen(pal.dark, 0.7));
      p.setBrush(m_held[n] ? pal.link : (pass == 1 ? pal.shadow : pal.text.darker(108)));
      p.drawRoundedRect(r, 1.5, 1.5);
    }

  auto labels = font();
  labels.setPixelSize(10);
  p.setFont(labels);
  p.setPen(pal.muted);
  for(int note = first; note <= last; note += 12)
  {
    const auto key = keyRect(note);
    const auto label = QStringLiteral("C%1").arg(note / 12 - 1);
    p.drawText(QRectF(key.left(), key.bottom(), 30, octaveLabelHeight),
               Qt::AlignLeft | Qt::AlignVCenter, label);
  }
}

void KeyboardStrip::press(int note)
{
  if(note == m_down)
    return;
  if(m_down >= 0)
    emit released(m_down);
  m_down = note;
  if(note >= 0)
    emit pressed(note);
}
void KeyboardStrip::mousePressEvent(QMouseEvent* e)
{
  if(e->button() == Qt::LeftButton)
    press(noteAt(e->position()));
}
void KeyboardStrip::mouseMoveEvent(QMouseEvent* e)
{
  if(e->buttons() & Qt::LeftButton)
    press(noteAt(e->position())); // sliding over the keys plays them one after the other
}
void KeyboardStrip::mouseReleaseEvent(QMouseEvent*)
{
  press(-1);
}

// ------------------------------------------------------- WaveformView
WaveformView::WaveformView(Host& host, QWidget* parent)
    : QWidget(parent)
    , m_host{host}
{
  m_animation.start();
  m_grains.reserve(2 * Host::heads);
  setFixedHeight(sizeHint().height());
  setMouseTracking(true);
}

void WaveformView::setSound(std::shared_ptr<Sound> sound)
{
  m_live.reset();
  m_grains.clear();
  m_sound = std::move(sound);
  rebuild();
  update();
}

void WaveformView::setLive(std::shared_ptr<Granola::LiveAudio> live, int seconds)
{
  if(!m_sound && m_live == live && m_live_seconds == seconds)
    return;
  if(m_live != live)
    m_grains.clear();
  m_sound.reset();
  m_live = std::move(live);
  m_live_seconds = seconds;
  rebuild();
  update();
}

void WaveformView::setLoading(const QString& what, double progress)
{
  if(what == m_loading && progress == m_loading_progress)
    return;
  m_loading = what;
  m_loading_progress = std::clamp(progress, 0., 1.);
  update();
}

void WaveformView::sync()
{
  // Refresh the overview at 15 Hz while the grain indicators update at 60 Hz.
  if(m_live && ++m_live_refresh >= 4)
  {
    m_live_refresh = 0;
    rebuild();
  }
  updateGrains();
  update();
}

void WaveformView::updateGrains()
{
  const double now = double(m_animation.nsecsElapsed()) * 1e-9;
  const double step = std::clamp(now - m_last_animation_frame, 0., 0.035);
  m_last_animation_frame = now;
  const auto frame = m_host.headMotions();
  for(int i = 0; i < frame.count; ++i)
  {
    const auto& head = frame.grains[i];
    const auto existing = std::find_if(m_grains.begin(), m_grains.end(), [&](const auto& grain) {
      return grain.id == head.id;
    });
    if(existing != m_grains.end())
    {
      existing->lastSeen = now;
      if(head.progress != existing->audioProgress)
      {
        // Follow fresh audio positions without jumping when a device renders several blocks at once.
        const double anchor = now - head.progress * head.seconds;
        existing->birth += std::clamp(anchor - existing->birth, -0.4 * step, 0.4 * step);
        existing->audioProgress = head.progress;
      }
    }
    else if(head.seconds > 0.)
      m_grains.push_back({head.id, head.path, head.firstFrame, now - head.progress * head.seconds,
                          head.seconds, now, head.progress});
  }
  std::erase_if(m_grains, [now](const auto& grain) {
    return now - grain.lastSeen > 0.045
           && (now > grain.birth + grain.seconds || now - grain.lastSeen > 0.12);
  });
}

std::size_t WaveformView::sourceFrames() const
{
  return m_live ? m_live_frames : m_sound ? m_sound->frames() : 0;
}

double WaveformView::sourceRate() const
{
  return m_live ? m_live->rate : m_sound ? m_sound->rate : 1.;
}

int WaveformView::sourceChannels() const
{
  return m_live ? m_live->channels : m_sound ? m_sound->channels() : 0;
}

void WaveformView::rebuild()
{
  m_base_stale = true;
  if(m_live)
  {
    m_live_end = m_live->end();
    m_live_frames = std::size_t(m_live->available(m_live_end, m_live_seconds));
  }
  const int w = std::max(width(), 1);
  const int shown = std::min(sourceChannels(), 8);
  m_lo.resize(shown);
  m_hi.resize(shown);
  const auto frames = sourceFrames();
  for(int c = 0; c < shown; c++)
  {
    m_lo[c].resize(w);
    m_hi[c].resize(w);
    for(int x = 0; x < w; x++)
    {
      const auto a = frames * x / w;
      const auto b = std::min(frames * (x + 1) / w + 1, frames);
      const auto step = m_live ? std::max(std::size_t(1), (b - a) / 24) : std::size_t(1);
      float lo = 0.f, hi = 0.f;
      for(auto i = a; i < b; i += step)
      {
        const float sample = m_live ? m_live->sample(m_live_end - frames + i, c)
                                    : m_sound->data[c][i];
        lo = std::min(lo, sample);
        hi = std::max(hi, sample);
      }
      m_lo[c][x] = lo;
      m_hi[c][x] = hi;
    }
  }
}

double WaveformView::regionLo() const
{
  return std::clamp(std::min(m_host.get(SampleStart), m_host.get(SampleEnd)), 0., 1.);
}
double WaveformView::regionLen() const
{
  const double hi = std::clamp(std::max(m_host.get(SampleStart), m_host.get(SampleEnd)), 0., 1.);
  return std::max(hi - regionLo(), 0.0005);
}
double WaveformView::keepFactor() const
{
  // With Keep time a grain reads as much more of the sound as it plays faster, to last as long
  return m_host.get(KeepTime) > 0.5 ? std::abs(m_host.get(Rate)) : 1.;
}
double WaveformView::partOfRegion() const
{
  if(m_host.get(DurationMode) < 0.5)
    return m_host.get(Duration) * keepFactor();
  if(sourceFrames() == 0)
    return 0.;
  return m_host.get(DurationTime) * keepFactor() * sourceRate() / (double(sourceFrames()) * regionLen());
}
SpreadSettings WaveformView::spreadSettings() const
{
  SpreadSettings s;
  s.place = std::clamp(shownPos(), 0., 1.);
  s.placeDev = m_host.get(PositionDev);
  s.folds = m_host.scanning();
  s.foldMode = int(m_host.get(ScanMode));
  s.regionLo = regionLo();
  s.regionLen = regionLen();
  s.timed = m_host.get(DurationMode) > 0.5;
  s.dur = m_host.get(Duration);
  const double frames = double(sourceFrames());
  s.durPart = frames > 0. ? m_host.get(DurationTime) * sourceRate() / frames : 0.;
  s.durDev = m_host.get(DurationDev);
  s.keepTime = m_host.get(KeepTime) > 0.5;
  s.rate = m_host.get(Rate);
  s.rateDev = m_host.get(RateDev);
  s.semitones = m_host.get(RateSemitones) > 0.5;
  s.wrap = m_host.get(Loop) > 0.5;
  s.minLen = frames > 0. ? 2. / frames : 0.0002;
  return s;
}
double WaveformView::shownPos() const
{
  return m_host.scanning() ? m_host.scanAt() : m_host.get(Position);
}

void WaveformView::paintEvent(QPaintEvent*)
{
  QPainter p(this);
  const auto pal = pxs::current();
  const auto drawLoading = [&] {
    if(m_loading.isEmpty())
      return;
    const double bw = std::min(420., width() - 24.);
    const QRectF box((width() - bw) / 2., height() / 2. - 22., bw, 44.);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(pal.link, 1));
    p.setBrush(pal.base);
    p.drawRoundedRect(box, 8, 8);
    p.setPen(pal.text);
    p.setFont(font());
    const QString text = QFontMetrics(font()).elidedText(m_loading, Qt::ElideMiddle, int(bw) - 24);
    p.drawText(box.adjusted(12, 4, -12, -14), Qt::AlignCenter, text);
    const QRectF bar = box.adjusted(12, box.height() - 12, -12, -7);
    p.setPen(Qt::NoPen);
    p.setBrush(pal.dark);
    p.drawRoundedRect(bar, 2, 2);
    p.setBrush(pal.link);
    p.drawRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * m_loading_progress, bar.height()), 2, 2);
  };
  const QColor accent = pal.link.darker(125);
  const int w = width(), h = height();
  QPainterPath frame;
  frame.addRoundedRect(QRectF(rect()), 12, 12);
  p.setRenderHint(QPainter::Antialiasing);
  p.setClipPath(frame);
  p.fillRect(rect(), pal.dark);
  if(m_lo.empty())
  {
    if(!m_loading.isEmpty())
    {
      drawLoading();
      return;
    }
    p.setRenderHint(QPainter::Antialiasing);
    QColor edge = pal.muted;
    edge.setAlpha(110);
    p.setPen(QPen(edge, 1.5, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(rect()).adjusted(14, 14, -14, -14), 12, 12);
    QFont big = font();
    big.setPointSizeF(big.pointSizeF() * 1.35);
    const double block = QFontMetricsF(big).height() + 6 + 2 * QFontMetricsF(font()).height();
    const double ty = std::max(18., (h - block) / 2.);
    p.setFont(big);
    p.setPen(pal.text);
    p.drawText(QRectF(0, ty, w, QFontMetricsF(big).height()), Qt::AlignHCenter | Qt::AlignTop, tr("Drop a sound or a folder here"));
    p.setFont(font());
    p.setPen(pal.muted);
    p.drawText(QRectF(0, ty + QFontMetricsF(big).height() + 6, w, 2 * QFontMetricsF(font()).height() + 4), Qt::AlignHCenter | Qt::AlignTop,
        tr("or use the File menu\nWAV · AIFF · MP3 · FLAC · M4A"));
    return;
  }

  const SpreadSettings st = spreadSettings();
  const double band = 34.;
  const double nominalStart = (regionLo() + std::clamp(shownPos(), 0., 1.) * regionLen()) * w;
  const double nominalEnd = std::clamp(nominalStart / w + partOfRegion() * regionLen(), 0., regionLo() + regionLen()) * w;
  const bool timed = m_host.get(DurationMode) >= 0.5;
  const qreal ratio = devicePixelRatioF();
  const QSize pixels = size() * ratio;
  if(m_base_stale || !m_spread_known || st != m_spread_key || w != m_spread_bins || m_base.size() != pixels
     || nominalStart != m_base_start || nominalEnd != m_base_end || timed != m_base_timed)
  {
    m_base_stale = false;
    m_base_start = nominalStart;
    m_base_end = nominalEnd;
    m_base_timed = timed;
    m_base = QPixmap(pixels);
    m_base.setDevicePixelRatio(ratio);
    m_base.fill(Qt::transparent);
    QPainter p(&m_base);
    p.setFont(font());
    p.setRenderHint(QPainter::Antialiasing);
    p.setClipPath(frame);
    p.fillRect(rect(), pal.dark);

    const int rows = int(m_lo.size());
    for(int c = 0; c < rows; c++)
    {
      const double mid = h * (c + 0.5) / rows, amp = h / rows * 0.46;
      p.setPen(accent);
      for(int x = 0; x < w && x < int(m_lo[c].size()); x++)
        p.drawLine(QPointF(x, mid - m_hi[c][x] * amp), QPointF(x, mid - m_lo[c][x] * amp - 0.5));
    }

    // Outside of the region: dimmed, with its edges
    const double rx0 = regionLo() * w, rx1 = (regionLo() + regionLen()) * w;
    QColor dim = pal.base.darker(125);
    dim.setAlpha(190);
    p.fillRect(QRectF(0, 0, rx0, h), dim);
    p.fillRect(QRectF(rx1, 0, w - rx1, h), dim);
    if(regionLen() < 0.999)
    {
      p.setPen(QPen(pal.text, 1));
      p.drawLine(QPointF(rx0, 0), QPointF(rx0, h));
      p.drawLine(QPointF(rx1, 0), QPointF(rx1, h));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(pal.text);
    for(double hx : {rx0, rx1})
    {
      const QPointF tri[] = {{hx - 5, 0}, {hx + 5, 0}, {hx, 8}};
      p.drawPolygon(tri, 3);
    }

    // Where the grains of these settings start, end and read, worked out as the
    // processor draws each grain, so that every deviation shows its effect
    if(!m_spread_known || st != m_spread_key || w != m_spread_bins)
    {
      m_spread.compute(st, w);
      m_spread_key = st;
      m_spread_bins = w;
      m_spread_known = true;
    }
    const GrainSpread& sp = m_spread;
    const QColor startColor = pal.secondaryAccent;
    const QColor endColor = pal.link;

    // The sound the grains read, lit by how often they read it
    for(int x = 0; x < w; x++)
    {
      const float c = sp.cover[std::size_t(x)];
      if(c <= 0.001f)
        continue;
      QColor t = pal.text;
      t.setAlpha(int(10 + 70 * std::sqrt(c)));
      p.fillRect(QRectF(x, 0, 1, h), t);
    }

    // Starts above, ends below: the share of grains that start (end) at each place, with where 95 % of them are
    const auto bell = [&](const std::vector<float>& d, bool top, const QColor& color) {
      float peak = 0.f;
      for(float v : d)
        peak = std::max(peak, v);
      if(peak <= 0.f)
        return;
      // Smoothed over a few pixels: the draws are many, the pixels more
      std::vector<float> sm(d.size());
      const int r = std::max(2, int(d.size()) / 120);
      for(int x = 0; x < int(d.size()); x++)
      {
        float sum = 0.f;
        int n = 0;
        for(int k = std::max(0, x - r); k <= std::min(int(d.size()) - 1, x + r); k++, n++)
          sum += d[std::size_t(k)];
        sm[std::size_t(x)] = sum / float(n);
      }
      float smooth_peak = 0.f;
      for(float v : sm)
        smooth_peak = std::max(smooth_peak, v);
      QPainterPath path;
      const double base = top ? band : h - band;
      path.moveTo(0, base);
      for(int x = 0; x < int(sm.size()); x++)
        path.lineTo(x + 0.5, base + (top ? -1. : 1.) * (sm[std::size_t(x)] / smooth_peak) * (band - 4.));
      path.lineTo(sm.size(), base);
      QColor fill = color;
      fill.setAlpha(110);
      p.setBrush(fill);
      p.setPen(QPen(color, 1));
      p.drawPath(path);
    };
    const bool spreadStarts = st.placeDev > 0. || st.folds;
    const bool spreadEnds = st.placeDev > 0. || st.durDev > 0. || (st.keepTime && st.rateDev > 0.);
    if(st.placeDev > 0.)
      bell(sp.starts, true, startColor);
    if(spreadEnds)
      bell(sp.ends, false, endColor);

    // The mean grain: from where it starts to where it ends
    QColor win = accent;
    win.setAlpha(50);
    p.setPen(Qt::NoPen);
    p.setBrush(win);
    p.drawRect(QRectF(nominalStart, band, std::max(nominalEnd - nominalStart, 1.), h - 2 * band));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(startColor, 1.5));
    p.drawLine(QPointF(nominalStart, 0), QPointF(nominalStart, h));
    p.setPen(QPen(endColor, 1.5));
    p.drawLine(QPointF(nominalEnd, 0), QPointF(nominalEnd, h));

    // Brackets: where 95 % of the grains start, where 95 % end, the thin ones the farthest
    const auto bracket = [&](double a, double b, double amin, double amax, double y, const QColor& color) {
      if((b - a) * w < 1.)
        return;
      p.setPen(QPen(color, 1, Qt::DotLine));
      p.drawLine(QPointF(amin * w, y), QPointF(amax * w, y));
      p.setPen(QPen(color, 2));
      p.drawLine(QPointF(a * w, y), QPointF(b * w, y));
      p.drawLine(QPointF(a * w, y - 4), QPointF(a * w, y + 4));
      p.drawLine(QPointF(b * w, y - 4), QPointF(b * w, y + 4));
    };
    if(spreadStarts)
      bracket(sp.startLo, sp.startHi, sp.startMin, sp.startMax, band + 4, startColor);
    if(spreadEnds)
      bracket(sp.endLo, sp.endHi, sp.endMin, sp.endMax, h - band - 4, endColor);

    // What each colour is, on a chip of its own so that the curves do not hide it
    QFont small = font();
    small.setPointSizeF(std::max(small.pointSizeF() * 0.85, 7.));
    p.setFont(small);
    const QString legendStart = tr("\u25CF start"), legendEnd = tr("\u25CF end"), legendHelp = tr("brighter = read more often");
    const QFontMetrics fm(small);
    const int gap = 10;
    const int lw = fm.horizontalAdvance(legendStart) + fm.horizontalAdvance(legendEnd) + fm.horizontalAdvance(legendHelp) + 4 * gap;
    const QRectF chip(w - lw - 8, 6, lw, 16);
    QColor chipColor = pal.base.darker(150);
    chipColor.setAlpha(215);
    p.setPen(Qt::NoPen);
    p.setBrush(chipColor);
    p.drawRoundedRect(chip, 4, 4);
    double lx = chip.left() + gap;
    p.setPen(startColor);
    p.drawText(QRectF(lx, chip.top(), 200, chip.height()), Qt::AlignLeft | Qt::AlignVCenter, legendStart);
    lx += fm.horizontalAdvance(legendStart) + gap;
    p.setPen(endColor);
    p.drawText(QRectF(lx, chip.top(), 200, chip.height()), Qt::AlignLeft | Qt::AlignVCenter, legendEnd);
    lx += fm.horizontalAdvance(legendEnd) + gap;
    p.setPen(pal.muted);
    p.drawText(QRectF(lx, chip.top(), 300, chip.height()), Qt::AlignLeft | Qt::AlignVCenter, legendHelp);
    p.setFont(font());
    if(m_host.get(DurationMode) < 0.5)
    {
      p.setPen(Qt::NoPen);
      p.setBrush(endColor);
      const QPointF tab[] = {{nominalEnd - 4, double(h)}, {nominalEnd + 4, double(h)}, {nominalEnd, double(h - 7)}};
      p.drawPolygon(tab, 3);
    }

  }
  p.drawPixmap(0, 0, m_base);

  // Follow the grain's read path horizontally and its lifetime vertically.
  const int heads = m_host.headCount();
  const double now = double(m_animation.nsecsElapsed()) * 1e-9;
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  for(const auto& grain : m_grains)
  {
    const double progress = std::clamp((now - grain.birth) / grain.seconds, 0., 1.);
    const double position = grain.path.position(progress);
    double visiblePosition = position;
    if(m_live)
    {
      if(m_live_frames < 2)
        continue;
      const double frame = double(grain.firstFrame) + position * grain.path.lastSample;
      visiblePosition = (frame - double(m_live_end - m_live_frames)) / double(m_live_frames - 1);
      if(visiblePosition < 0. || visiblePosition > 1.)
        continue;
    }
    const double x = std::clamp(visiblePosition * w, 3., std::max(3., w - 3.));
    const double y = h - band - 8 - progress * std::max(0., h - 2 * band - 16);
    const double edge = std::clamp(std::min(progress, 1. - progress) * 8., 0., 1.);
    const double gone = std::clamp((0.12 - (now - grain.lastSeen)) / 0.075, 0., 1.);
    double seam = 1.;
    if(grain.path.loopLength > 0.)
    {
      const double offset = position * grain.path.lastSample - grain.path.loopStart;
      const double length = grain.path.loopLength;
      const double fadeDistance = std::min(length * 0.15,
          std::abs(grain.path.travel) * 0.006 / grain.seconds);
      if(fadeDistance > 0.)
        seam = std::clamp(std::min(offset, length - offset) / fadeDistance, 0., 1.);
    }
    const double opacity = edge * gone * seam;
    QColor line = pal.warn;
    line.setAlphaF(0.23 * opacity);
    p.setPen(QPen(line, 1));
    p.drawLine(QPointF(x, band), QPointF(x, h - band));
    p.setPen(Qt::NoPen);
    QColor dot = pal.warn;
    dot.setAlphaF(0.9 * opacity);
    p.setBrush(dot);
    p.drawEllipse(QPointF(x, y), 3., 3.);
  }

  // The point under the cursor, in seconds
  if(m_hover >= 0 && m_hover < w && m_drag == Drag::None)
  {
    QColor hv = pal.text;
    hv.setAlpha(70);
    p.setPen(QPen(hv, 1, Qt::DotLine));
    p.drawLine(QPointF(m_hover, 0), QPointF(m_hover, h));
    const double position = m_hover / w - (m_live ? 1. : 0.);
    const QString t = QString::number(position * double(sourceFrames()) / sourceRate(), 'f', 2) + " s";
    const QFontMetrics fmh(font());
    const double tw = fmh.horizontalAdvance(t) + 10;
    const double tx = std::clamp(m_hover + 6, 4., w - tw - 4.);
    QColor bg = pal.base.darker(150);
    bg.setAlpha(225);
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(QRectF(tx, h / 2. - 9, tw, 18), 4, 4);
    p.setPen(pal.text);
    p.drawText(QRectF(tx, h / 2. - 9, tw, 18), Qt::AlignCenter, t);
  }

  // What the grains are doing, in numbers
  p.setPen(pal.text);
  p.drawText(QRect(12, 5, w - 24, 16), Qt::AlignLeft | Qt::AlignVCenter,
      QString("%1  ·  %2 s  ·  %3 ch  ·  %4 Hz")
          .arg(m_live ? tr("Live input") : QString::fromStdString(m_sound->name))
          .arg(double(sourceFrames()) / sourceRate(), 0, 'f', 2).arg(sourceChannels()).arg(int(sourceRate())));
  p.setPen(pal.muted);
  p.drawText(QRect(12, 21, w - 24, 16), Qt::AlignLeft | Qt::AlignVCenter,
      tr("Position %1 \u00b1 %2 %  \u00b7  %n grain(s) playing", nullptr, heads)
          .arg(m_host.get(Position), 0, 'f', 2).arg(int(std::round(m_host.get(PositionDev) * 100))));
  drawLoading();

}

void WaveformView::mousePressEvent(QMouseEvent* e)
{
  if(sourceFrames() == 0)
    return;
  const double w = std::max(width(), 1), x = std::clamp(e->position().x() / w, 0., 1.);
  const double grab = 7. / w;
  const double pos = std::clamp(shownPos(), 0., 1.);
  const double x1 = regionLo() + std::clamp(pos + std::clamp(partOfRegion(), 0., 1.), 0., 1.) * regionLen();
  if(e->position().y() < 10 && std::abs(x - regionLo()) < grab * 2)
    m_drag = Drag::Start;
  else if(e->position().y() < 10 && std::abs(x - (regionLo() + regionLen())) < grab * 2)
    m_drag = Drag::End;
  else if(m_host.get(DurationMode) < 0.5 && std::abs(x - x1) < grab)
    m_drag = Drag::Duration;
  else
  {
    m_drag = Drag::Position;
    emit valueEdited(Position, std::clamp((x - regionLo()) / regionLen(), 0., 1.));
  }
}

void WaveformView::mouseMoveEvent(QMouseEvent* e)
{
  m_hover = e->position().x();
  update();
  const double w = std::max(width(), 1), x = std::clamp(e->position().x() / w, 0., 1.);
  switch(m_drag)
  {
    case Drag::Start: emit valueEdited(SampleStart, std::min(x, m_host.get(SampleEnd))); break;
    case Drag::End: emit valueEdited(SampleEnd, std::max(x, m_host.get(SampleStart))); break;
    case Drag::Position: emit valueEdited(Position, std::clamp((x - regionLo()) / regionLen(), 0., 1.)); break;
    case Drag::Duration: {
      const double pos = std::clamp(m_host.get(Position), 0., 1.);
      emit valueEdited(Duration, std::clamp(((x - regionLo()) / regionLen() - pos) / std::max(keepFactor(), 1e-3), 0., 1.));
      break;
    }
    case Drag::None: {
      const double rel = (x - regionLo()) / regionLen();
      const bool near_edge = e->position().y() < 10
                             && (std::abs(x - regionLo()) < 14 / w || std::abs(x - regionLo() - regionLen()) < 14 / w);
      setCursor(near_edge || std::abs(rel - std::clamp(shownPos(), 0., 1.) - partOfRegion()) * regionLen() < 7 / w
                    ? Qt::SizeHorCursor : Qt::ArrowCursor);
    }
  }
}

// --------------------------------------------------------- WindowView
void WindowView::set(int shape, double x, double y)
{
  m_shape = shape;
  m_x = x;
  m_y = y;
  update();
}
void WindowView::pick(QPointF p)
{
  emit edited(std::clamp(p.x() / std::max(width(), 1), 0., 1.), std::clamp(1. - p.y() / std::max(height(), 1), 0., 1.));
}
void WindowView::paintEvent(QPaintEvent*)
{
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const auto pal = pxs::current();
  QPainterPath frame;
  frame.addRoundedRect(QRectF(rect()), 10, 10);
  p.setClipPath(frame);
  p.fillRect(rect(), pal.dark);
  const auto win = Granola::window_shape::from_pad(m_shape, m_x, m_y);
  QPainterPath path;
  const int w = width(), h = height() - 4;
  path.moveTo(0, h);
  for(int i = 0; i <= w; i++)
    path.lineTo(i, h - win(double(i) / w) * (h - 8));
  path.lineTo(w, h);
  QLinearGradient wg(0, 0, w, 0);
  QColor c0 = pal.in, c1 = pal.secondaryAccent;
  c0.setAlpha(110);
  c1.setAlpha(110);
  wg.setColorAt(0., c0);
  wg.setColorAt(1., c1);
  p.setBrush(wg);
  QLinearGradient wl(0, 0, w, 0);
  wl.setColorAt(0., pal.in);
  wl.setColorAt(1., pal.secondaryAccent);
  p.setPen(QPen(QBrush(wl), 2));
  p.drawPath(path);
  p.setBrush(pal.text);
  p.setPen(Qt::NoPen);
  p.drawEllipse(QPointF(m_x * w, (1. - m_y) * height()), 3.5, 3.5);
}
}
