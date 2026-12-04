#include "widgets.hpp"

#include "Window.hpp"
#include "logo.hpp"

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
LevelMeter::LevelMeter(QWidget* parent) : QWidget{parent}
{
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  setFixedHeight(26);
}

void LevelMeter::setLevel(float level, float hold, bool clipped)
{
  if(level == m_level && hold == m_hold && clipped == m_clip)
    return;
  m_level = level;
  m_hold = hold;
  m_clip = clipped;
  update();
}

void LevelMeter::paintEvent(QPaintEvent*)
{
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const auto pal = pxs::current();
  const QRectF r(0.5, 0.5, width() - 1., 12.);
  p.setPen(QPen(pal.light, 1));
  p.setBrush(pal.dark);
  p.drawRoundedRect(r, 5, 5);
  // -60 dB at the left, 0 at the right
  const auto at = [&](float v) {
    const double db = v > 1e-3f ? 20. * std::log10(double(v)) : -60.;
    return r.left() + std::clamp((db + 60.) / 60., 0., 1.) * r.width();
  };
  // Cyan, then yellow, then red: the colours of the logo's two sides meeting
  QLinearGradient g(r.left(), 0, r.right(), 0);
  g.setColorAt(0., pal.ok);
  g.setColorAt(0.72, pal.ok.lighter(115));
  g.setColorAt(0.86, pal.warn);
  g.setColorAt(1., pal.bad);
  p.setPen(Qt::NoPen);
  p.setBrush(g);
  p.save();
  QPainterPath clip;
  clip.addRoundedRect(r.adjusted(1.5, 1.5, -1.5, -1.5), 4, 4);
  p.setClipPath(clip);
  p.drawRect(QRectF(r.left() + 1, r.top() + 1, std::max(at(m_level) - r.left() - 1, 0.), r.height() - 2));
  p.restore();
  if(m_hold > 1e-3f)
  {
    p.setPen(QPen(pal.text, 2, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(at(m_hold), r.top() + 3), QPointF(at(m_hold), r.bottom() - 3));
  }
  if(m_clip)
  {
    p.setPen(Qt::NoPen);
    p.setBrush(pal.bad);
    p.drawRoundedRect(QRectF(r.right() - 9, r.top() + 2, 7, r.height() - 4), 3, 3);
  }
  // The scale
  QFont small = font();
  small.setPointSizeF(std::max(small.pointSizeF() * 0.78, 7.));
  p.setFont(small);
  p.setPen(pal.placeholder);
  for(int db : {-60, -48, -36, -24, -12, -6, 0})
  {
    const double x = r.left() + (db + 60.) / 60. * r.width();
    p.drawLine(QPointF(x, r.bottom() + 2), QPointF(x, r.bottom() + 4));
    const QString t = db == 0 ? QStringLiteral("0 dB") : QString::number(db);
    const double tw = QFontMetricsF(small).horizontalAdvance(t);
    p.drawText(QPointF(std::clamp(x - tw / 2, 0., width() - tw), height() - 1.5), t);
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
bool isBlack(int note)
{
  const int n = note % 12;
  return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
}
int whiteIndex(int note) // how many white keys lie below it, from the first
{
  int n = 0;
  for(int i = KeyboardStrip::first; i < note; i++)
    n += !isBlack(i);
  return n;
}
}

QRectF KeyboardStrip::keyRect(int note) const
{
  int whites = 0;
  for(int i = first; i <= last; i++)
    whites += !isBlack(i);
  const double kw = double(width()) / whites;
  if(!isBlack(note))
    return QRectF(whiteIndex(note) * kw, 0, kw, height());
  const double bw = kw * 0.62;
  return QRectF(whiteIndex(note) * kw - bw / 2, 0, bw, height() * 0.6);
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
  static const char* letters[] = {"A", "", "S", "", "D", "F", "", "G", "", "H", "", "J", "K"};
  for(int pass = 0; pass < 2; pass++)
    for(int n = first; n <= last; n++)
    {
      if(isBlack(n) != (pass == 1))
        continue;
      const QRectF r = keyRect(n).adjusted(0.5, 0.5, -0.5, -0.5);
      const bool held = m_held[n];
      p.setPen(QPen(pal.dark, 1));
      p.setBrush(held ? pal.out : (pass == 1 ? pal.shadow : pal.text.darker(108)));
      p.drawRoundedRect(r, 3, 3);
      if(pass == 0 && n - first < 13 && *letters[n - first])
      {
        p.setPen(held ? pal.dark : pal.muted.darker(120));
        p.drawText(r.adjusted(0, 0, 0, -3), Qt::AlignHCenter | Qt::AlignBottom, letters[n - first]);
      }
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
  setMinimumHeight(120);
  setMouseTracking(true);
}

void WaveformView::setSound(std::shared_ptr<Sound> sound)
{
  m_sound = std::move(sound);
  rebuild();
  update();
}

void WaveformView::rebuild()
{
  m_lo.clear();
  m_hi.clear();
  if(!m_sound || m_sound->channels() == 0)
    return;
  const int w = std::max(width(), 1);
  const int shown = std::min(m_sound->channels(), 8);
  m_lo.assign(shown, std::vector<float>(w, 0.f));
  m_hi.assign(shown, std::vector<float>(w, 0.f));
  const double n = double(m_sound->frames());
  for(int c = 0; c < shown; c++)
  {
    const auto& d = m_sound->data[c];
    for(int x = 0; x < w; x++)
    {
      const auto a = std::size_t(n * x / w), b = std::min(std::size_t(n * (x + 1) / w) + 1, d.size());
      float lo = 0.f, hi = 0.f;
      for(auto i = a; i < b; i++)
      {
        lo = std::min(lo, d[i]);
        hi = std::max(hi, d[i]);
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
  if(!m_sound || m_sound->frames() == 0)
    return 0.;
  return m_host.get(DurationTime) * keepFactor() * m_sound->rate / (double(m_sound->frames()) * regionLen());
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
  const double frames = m_sound ? double(m_sound->frames()) : 0.;
  s.durPart = frames > 0. ? m_host.get(DurationTime) * m_sound->rate / frames : 0.;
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
  const QColor accent = pal.link.darker(125);
  const int w = width(), h = height();
  QPainterPath frame;
  frame.addRoundedRect(QRectF(rect()), 12, 12);
  p.setRenderHint(QPainter::Antialiasing);
  p.setClipPath(frame);
  p.fillRect(rect(), pal.dark);
  if(!m_sound || m_lo.empty())
  {
    p.setRenderHint(QPainter::Antialiasing);
    QColor edge = pal.muted;
    edge.setAlpha(110);
    p.setPen(QPen(edge, 1.5, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(rect()).adjusted(14, 14, -14, -14), 12, 12);
    // The mark, the invitation and what it takes, centred as one block
    const double lh = std::clamp(h * 0.26, 24., 64.), lw = lh * 424. / 256.;
    QFont big = font();
    big.setPointSizeF(big.pointSizeF() * 1.35);
    const double block = lh + 12 + QFontMetricsF(big).height() + 6 + 2 * QFontMetricsF(font()).height();
    const double top = std::max(18., (h - block) / 2.);
    app::paintLogo(p, QRectF(w / 2. - lw / 2, top, lw, lh));
    p.setFont(big);
    p.setPen(pal.text);
    const double ty = top + lh + 12;
    p.drawText(QRectF(0, ty, w, QFontMetricsF(big).height()), Qt::AlignHCenter | Qt::AlignTop, tr("Drop a sound or a folder here"));
    p.setFont(font());
    p.setPen(pal.muted);
    p.drawText(QRectF(0, ty + QFontMetricsF(big).height() + 6, w, 2 * QFontMetricsF(font()).height() + 4), Qt::AlignHCenter | Qt::AlignTop,
        tr("or use the File menu\nWAV · AIFF · MP3 · FLAC · M4A"));
    return;
  }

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
  const SpreadSettings st = spreadSettings();
  if(!m_spread_known || st != m_spread_key || w != m_spread_bins)
  {
    m_spread.compute(st, w);
    m_spread_key = st;
    m_spread_bins = w;
    m_spread_known = true;
  }
  const GrainSpread& sp = m_spread;
  const QColor startColor = pal.in;
  const QColor endColor = pal.out;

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

  const double nominalStart = (regionLo() + std::clamp(shownPos(), 0., 1.) * regionLen()) * w;
  const double nominalEnd = std::clamp(nominalStart / w + partOfRegion() * regionLen(), 0., regionLo() + regionLen()) * w;

  // Starts above, ends below: the share of grains that start (end) at each place, with where 95 % of them are
  const double band = 34.;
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

  // Each playing grain: a faint line at where it reads, and a dot as big and bright as its window, at a height of its own
  const int heads = m_host.headCount();
  p.setRenderHint(QPainter::Antialiasing);
  for(int i = 0; i < heads; i++)
  {
    const double amp = m_host.headAmp(i);
    const double x = std::round(m_host.headPos(i) * w) + 0.5;
    QColor line = pal.text;
    line.setAlpha(int(18 + amp * 50));
    p.setPen(QPen(line, 1));
    p.drawLine(QPointF(x, 0), QPointF(x, h));
    QColor dot = pal.warn;
    dot.setAlpha(int(90 + amp * 165));
    const double y = band + 8 + std::fmod(i * 0.6180339887, 1.) * (h - 2 * band - 16);
    p.setPen(Qt::NoPen);
    p.setBrush(dot);
    p.drawEllipse(QPointF(x, y), 2. + 3. * amp, 2. + 3. * amp);
  }

  // The point under the cursor, in seconds
  if(m_hover >= 0 && m_hover < w && m_drag == Drag::None)
  {
    QColor hv = pal.text;
    hv.setAlpha(70);
    p.setPen(QPen(hv, 1, Qt::DotLine));
    p.drawLine(QPointF(m_hover, 0), QPointF(m_hover, h));
    const QString t = QString::number(m_hover / w * m_sound->seconds(), 'f', 2) + " s";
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
      QString("%1  ·  %2 s  ·  %3 ch  ·  %4 Hz").arg(QString::fromStdString(m_sound->name)).arg(m_sound->seconds(), 0, 'f', 2)
          .arg(m_sound->channels()).arg(int(m_sound->rate)));
  p.setPen(pal.muted);
  p.drawText(QRect(12, 21, w - 24, 16), Qt::AlignLeft | Qt::AlignVCenter,
      tr("Position %1 \u00b1 %2 %  \u00b7  %n grain(s) playing", nullptr, heads)
          .arg(m_host.get(Position), 0, 'f', 2).arg(int(std::round(m_host.get(PositionDev) * 100))));

}

void WaveformView::mousePressEvent(QMouseEvent* e)
{
  if(!m_sound)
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
  QColor c0 = pal.in, c1 = pal.out;
  c0.setAlpha(110);
  c1.setAlpha(110);
  wg.setColorAt(0., c0);
  wg.setColorAt(1., c1);
  p.setBrush(wg);
  QLinearGradient wl(0, 0, w, 0);
  wl.setColorAt(0., pal.in);
  wl.setColorAt(1., pal.out);
  p.setPen(QPen(QBrush(wl), 2));
  p.drawPath(path);
  p.setBrush(pal.text);
  p.setPen(Qt::NoPen);
  p.drawEllipse(QPointF(m_x * w, (1. - m_y) * height()), 3.5, 3.5);
}
}
