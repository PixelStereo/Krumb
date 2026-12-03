#include "widgets.hpp"

#include "Window.hpp"

#include <Fields.h>
#include <pxs/Theme.h>

#include <QFontMetrics>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace app
{
// ---------------------------------------------------------------- ChoiceField
namespace
{
constexpr int arrow_w = 18;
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
  return {2 * arrow_w + 24, fontMetrics().height() + 10};
}

QSize ChoiceField::sizeHint() const
{
  int w = 0;
  const QFontMetrics fm = fontMetrics();
  for(const auto& s : m_items)
    w = std::max(w, fm.horizontalAdvance(s));
  return {w + 2 * arrow_w + 12, fm.height() + 10};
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
  const auto pal = pxs::current();
  const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
  p.setPen(QPen(hasFocus() ? pal.link : pal.border, 1));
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

// ---------------------------------------------------------------- Knob
class Knob::Dial : public QWidget
{
public:
  Dial(double min, double max, double def, double skew, Knob& owner)
      : m_min{min}, m_max{max}, m_def{def}, m_skew{skew}, m_owner{owner}
  {
    setCursor(Qt::SizeVerCursor);
    setFixedSize(46, 46);
  }
  double norm() const
  {
    const double n = std::clamp((m_owner.m_value - m_min) / (m_max - m_min), 0., 1.);
    return std::pow(n, 1. / m_skew);
  }
  double fromNorm(double n) const
  {
    return m_min + (m_max - m_min) * std::pow(std::clamp(n, 0., 1.), m_skew);
  }

protected:
  void paintEvent(QPaintEvent*) override
  {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto pal = pxs::current();
    p.setPen(Qt::NoPen);
    p.setBrush(pal.dark);
    p.drawEllipse(rect().adjusted(1, 1, -1, -1));
    const QRectF arc = QRectF(rect()).adjusted(5, 5, -5, -5);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(pal.border, 3, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(arc, 225 * 16, -270 * 16);
    // From the middle for a range that goes below 0
    const double zero = m_min < 0 ? std::pow(std::clamp((0 - m_min) / (m_max - m_min), 0., 1.), 1. / m_skew) : 0.;
    p.setPen(QPen(pal.link, 3, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(arc, int((225 - 270 * zero) * 16), int(-270 * 16 * (norm() - zero)));
  }
  void mousePressEvent(QMouseEvent* e) override
  {
    m_press = e->position();
    m_press_norm = norm();
  }
  void mouseMoveEvent(QMouseEvent* e) override
  {
    if(!(e->buttons() & Qt::LeftButton))
      return;
    const double fine = (e->modifiers() & Qt::ShiftModifier) ? 0.1 : 1.;
    set(fromNorm(m_press_norm + (m_press.y() - e->position().y()) / 150. * fine));
  }
  void mouseDoubleClickEvent(QMouseEvent*) override { set(m_def); }
  void set(double v)
  {
    if(v != m_owner.m_value)
    {
      m_owner.setValue(v);
      emit m_owner.edited(m_owner.m_value);
    }
  }

private:
  double m_min, m_max, m_def, m_skew;
  Knob& m_owner;
  QPointF m_press;
  double m_press_norm{0};
};

Knob::Knob(const QString& label, double min, double max, double def, int decimals, double skew,
    bool dial, QWidget* parent)
    : QWidget(parent)
    , m_value{def}
{
  auto* l = new QVBoxLayout(this);
  l->setContentsMargins(2, 0, 2, 0);
  l->setSpacing(1);
  auto* name = new QLabel(label);
  name->setAlignment(Qt::AlignCenter);
  name->setObjectName("caption");
  l->addWidget(name);
  if(dial)
  {
    m_dial = new Dial(min, max, def, skew, *this);
    l->addWidget(m_dial, 0, Qt::AlignHCenter);
  }
  m_field = new SliderField;
  m_field->setNumberOnly(true);
  m_field->setRange(min, max);
  m_field->setDecimals(decimals);
  m_field->setSingleStep(decimals == 0 ? 1. : std::pow(10., -decimals));
  m_field->setValue(def);
  m_field->setFixedWidth(70);
  connect(m_field, &SliderField::valueEdited, this, [this](double v) {
    m_value = v;
    if(m_dial)
      m_dial->update();
    emit edited(v);
  });
  l->addWidget(m_field, 0, Qt::AlignHCenter);
}

void Knob::setValue(double v)
{
  m_value = v;
  if(!m_field->isEditing())
    m_field->setValue(v);
  if(m_dial)
    m_dial->update();
}

// ------------------------------------------------------- WaveformView
WaveformView::WaveformView(Host& host, QWidget* parent)
    : QWidget(parent)
    , m_host{host}
{
  setMinimumHeight(150);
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
double WaveformView::partOfRegion() const
{
  if(m_host.get(DurationMode) < 0.5)
    return m_host.get(Duration);
  if(!m_sound || m_sound->frames() == 0)
    return 0.;
  return std::min(m_host.get(DurationTime) * m_sound->rate / (double(m_sound->frames()) * regionLen()), 1.);
}
double WaveformView::shownPos() const
{
  return m_host.scanning() ? m_host.scanAt() : m_host.get(Position);
}

void WaveformView::paintEvent(QPaintEvent*)
{
  QPainter p(this);
  const auto pal = pxs::current();
  const QColor accent = pal.link;
  const int w = width(), h = height();
  p.fillRect(rect(), pal.base.darker(125));
  if(!m_sound || m_lo.empty())
  {
    p.setPen(pal.muted);
    p.drawText(rect(), Qt::AlignCenter, tr("Drop a sound file or a folder here, or use Open"));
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

  // The window of a grain: from Position, as long as a grain reads
  const double pos = std::clamp(shownPos(), 0., 1.);
  const double x0 = (regionLo() + pos * regionLen()) * w;
  const double x1 = (regionLo() + std::clamp(pos + std::clamp(partOfRegion(), 0., 1.), 0., 1.) * regionLen()) * w;
  QColor win = accent;
  win.setAlpha(60);
  p.fillRect(QRectF(x0, 0, std::max(x1 - x0, 1.), h), win);
  p.setPen(QPen(accent.lighter(130), 1));
  p.drawLine(QPointF(x0, 0), QPointF(x0, h));
  p.drawLine(QPointF(x1, 0), QPointF(x1, h));

  // The deviations as whiskers: position around the start at the top,
  // duration around the end at the bottom (two of the deviation's sigma)
  QColor wc = accent.lighter(150);
  wc.setAlpha(210);
  p.setPen(QPen(wc, 1));
  const auto whisker = [&](double xa, double xb, double y) {
    p.drawLine(QPointF(xa, y), QPointF(xb, y));
    p.drawLine(QPointF(xa, y - 3), QPointF(xa, y + 3));
    p.drawLine(QPointF(xb, y - 3), QPointF(xb, y + 3));
  };
  if(const double pj = m_host.get(PositionDev) / 2. * regionLen() * w; pj > 0.5)
    whisker(x0 - pj, x0 + pj, 12);
  if(m_host.get(DurationMode) > 0.5)
  {
    const double f = std::exp2(m_host.get(DurationDev) / 2.);
    if(m_host.get(DurationDev) > 0. && (x1 - x0) * (f - 1. / f) > 1.)
      whisker(x0 + (x1 - x0) / f, x0 + (x1 - x0) * f, h - 6);
  }
  else if(const double dj = m_host.get(DurationDev) / 2. * regionLen() * w; dj > 0.5)
    whisker(x1 - dj, x1 + dj, h - 6);

  // One bar per playing grain, the full height, as bright as its window
  const int heads = m_host.headCount();
  for(int i = 0; i < heads; i++)
  {
    QColor c = Qt::white;
    c.setAlpha(int(64 + m_host.headAmp(i) * 191));
    p.setPen(QPen(c, 1));
    const double x = std::round(m_host.headPos(i) * w) + 0.5;
    p.drawLine(QPointF(x, 0), QPointF(x, h));
  }

  p.setPen(pal.muted);
  p.drawText(QRect(10, 6, w - 20, 16), Qt::AlignLeft | Qt::AlignVCenter,
      QString("%1, %2 s, %3 ch").arg(QString::fromStdString(m_sound->name)).arg(m_sound->seconds(), 0, 'f', 2).arg(m_sound->channels()));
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
  const double w = std::max(width(), 1), x = std::clamp(e->position().x() / w, 0., 1.);
  switch(m_drag)
  {
    case Drag::Start: emit valueEdited(SampleStart, std::min(x, m_host.get(SampleEnd))); break;
    case Drag::End: emit valueEdited(SampleEnd, std::max(x, m_host.get(SampleStart))); break;
    case Drag::Position: emit valueEdited(Position, std::clamp((x - regionLo()) / regionLen(), 0., 1.)); break;
    case Drag::Duration: {
      const double pos = std::clamp(m_host.get(Position), 0., 1.);
      emit valueEdited(Duration, std::clamp((x - regionLo()) / regionLen() - pos, 0., 1.));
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
  p.fillRect(rect(), pal.base.darker(110));
  const auto win = Granola::window_shape::from_pad(m_shape, m_x, m_y);
  QPainterPath path;
  const int w = width(), h = height() - 4;
  path.moveTo(0, h);
  for(int i = 0; i <= w; i++)
    path.lineTo(i, h - win(double(i) / w) * (h - 8));
  path.lineTo(w, h);
  QColor fill = pal.link;
  fill.setAlpha(90);
  p.setBrush(fill);
  p.setPen(QPen(pal.link, 1.5));
  p.drawPath(path);
  p.setBrush(pal.text);
  p.setPen(Qt::NoPen);
  p.drawEllipse(QPointF(m_x * w, (1. - m_y) * height()), 3.5, 3.5);
}
}
