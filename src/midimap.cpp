#include "midimap.hpp"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>

namespace app
{
namespace
{
QStringList split(const char* s) { return s ? QString(s).split(',') : QStringList{}; }
const QString root = QStringLiteral("krumb/");
}

QString MidiMap::pathOf(P id) { return root + QString::fromUtf8(defs[id].address); }
QString MidiMap::triggerPath() { return root + QStringLiteral("play/trigger"); }

std::optional<P> MidiMap::controlOf(const QString& path)
{
  for(const Def& d : defs)
    if(pathOf(d.id) == path)
      return d.id;
  return std::nullopt;
}

QString MidiMap::labelOf(const QString& path)
{
  if(path == triggerPath())
    return QStringLiteral("Trigger");
  if(const auto id = controlOf(path))
  {
    for(const Def& base : defs)
      if(deviationOf(base.id) == *id)
        return tr("%1 › %2 Spread").arg(QString::fromUtf8(base.section), QString::fromUtf8(base.label));
    return QString("%1 › %2").arg(QString::fromUtf8(defs[*id].section), QString::fromUtf8(defs[*id].label));
  }
  return path;
}

MidiMap::MidiMap(Io io, QObject* parent) : QObject(parent), m_io(std::move(io)), m_runner(*this), m_inputs(this)
{
  // What a controller sends is told to the runner from the port's thread, the notes first to whoever plays them
  m_inputs.setCallback([this](const InteractionEvent& e) {
    if(m_thru)
      m_thru(e);
    m_runner.feed(e);
  });
}

MidiMap::~MidiMap() { m_inputs.setWanted(false); }

void MidiMap::arm(const QString& path)
{
  m_pending = path;
  m_runner.setLearning(true, InteractionSource::Midi);
  m_inputs.setWanted(true);
}

void MidiMap::disarm()
{
  m_pending.clear();
  m_runner.setLearning(false);
}

void MidiMap::tick(double dt)
{
  m_runner.step(dt);
  if(m_pending.isEmpty())
    return;
  const auto heard = m_runner.takeLearned();
  if(heard.empty())
    return;
  // One controller for a control: the one it had goes
  for(const Interaction& it : m_runner.interactions())
    if(it.param == m_pending)
      m_runner.removeInteraction(it.id);
  Interaction it;
  it.source = InteractionSource::Midi;
  pxs::midi::learn(it, heard.front());
  it.name = it.label();
  it.layer = 0;
  it.param = m_pending;
  it.takeover = Takeover::Jump;
  // What the controller gives, 0 to 1, as the control takes it: a Remap over its range, which the filters then edit
  if(const auto id = controlOf(m_pending))
  {
    const Def& d = defs[*id];
    if(d.kind == Kind::Float || d.kind == Kind::Int)
      it.filters.push_back(InteractionStage::remap(0, 1, d.min, d.max));
    else if(d.kind == Kind::Choice)
      it.filters.push_back(InteractionStage::remap(0, 1, 0, split(d.keys).size() - 1));
  }
  m_runner.configureTarget(it, 0, m_pending);
  const quint64 id = m_runner.addInteraction(it);
  disarm();
  emit learnedAs(id);
  emit changed();
}

bool MidiMap::claims(const InteractionEvent& e) const
{
  for(const Interaction& it : m_runner.interactions())
    if(it.enabled && it.matches(e))
      return true;
  return false;
}

bool MidiMap::setEnabled(quint64 id, bool on)
{
  for(Interaction it : m_runner.interactions())
    if(it.id == id)
    {
      it.enabled = on;
      if(!m_runner.setInteraction(it))
        return false;
      emit fieldsEdited();
      return true;
    }
  return false;
}

bool MidiMap::setChain(quint64 id, const std::vector<InteractionStage>& chain)
{
  for(Interaction it : m_runner.interactions())
    if(it.id == id)
    {
      it.filters = chain;
      if(!m_runner.setInteraction(it))
        return false;
      emit fieldsEdited();
      return true;
    }
  return false;
}

bool MidiMap::remove(quint64 id)
{
  const bool ok = m_runner.removeInteraction(id);
  if(ok)
    emit changed();
  return ok;
}

void MidiMap::clear()
{
  disarm();
  m_runner.setInteractions({});
  emit changed();
}

bool MidiMap::telemetry(quint64 id, InteractionTelemetry* out) const
{
  std::vector<InteractionTelemetry> all;
  m_runner.sampleLevels(&all);
  for(const auto& t : all)
    if(t.id == id)
    {
      *out = t;
      return true;
    }
  return false;
}

QJsonObject MidiMap::toJson() const { return QJsonDocument::fromJson(m_runner.toJson()).object(); }

bool MidiMap::load(const QJsonObject& doc, QString* error)
{
  QJsonObject only;
  for(const char* key : {"interactions", "interaction_groups", "interaction_graph"})
    if(doc.contains(QLatin1String(key)))
      only[QLatin1String(key)] = doc.value(QLatin1String(key));
  if(!m_runner.load(QJsonDocument(only).toJson(QJsonDocument::Compact), error))
    return false;
  emit changed();
  return true;
}

// ---- the host of the runner: a control is its dial. The dials of Krumb bend their range (value = min + range * n^skew), and a
// controller goes through the dial, so that the middle of a fader is the middle of the dial
bool MidiMap::parameterInfo(quint64 holder, const QString& path, ParamInfo* info) const
{
  if(holder != 0)
    return false;
  ParamInfo i;
  i.path = path;
  if(path == triggerPath())
  {
    i.label = QStringLiteral("Trigger");
    i.type = ParamInfo::Type::Trigger;
    i.action = true;
    *info = i;
    return true;
  }
  const auto id = controlOf(path);
  if(!id)
    return false;
  const Def& d = defs[*id];
  i.label = QString::fromUtf8(d.label);
  switch(d.kind)
  {
    case Kind::Float: i.type = ParamInfo::Type::Float; break;
    case Kind::Int: i.type = ParamInfo::Type::Int; break;
    case Kind::Bool: i.type = ParamInfo::Type::Bool; break;
    case Kind::Choice: i.type = ParamInfo::Type::Choice; break;
  }
  i.ramp = (d.kind == Kind::Float || d.kind == Kind::Int) ? ParamInfo::Ramp::Linear : ParamInfo::Ramp::Cut;
  i.min = i.lo = d.min;
  i.max = i.hi = d.max;
  i.step = d.kind == Kind::Float ? (d.max - d.min) / 100. : 1.;
  i.defaultValue = d.def;
  i.animatable = d.kind == Kind::Float || d.kind == Kind::Int;
  if(d.kind == Kind::Choice)
    i.choices = split(d.keys);
  *info = i;
  return true;
}

bool MidiMap::readNumber(quint64 holder, const QString& path, double* value) const
{
  const auto id = holder == 0 ? controlOf(path) : std::nullopt;
  if(!id)
    return false;
  const Def& d = defs[*id];
  const double v = m_io.read(*id);
  if(d.kind == Kind::Float && d.skew != 1. && d.max > d.min)
  {
    const double n = std::clamp((v - d.min) / (d.max - d.min), 0., 1.);
    *value = d.min + (d.max - d.min) * std::pow(n, 1. / d.skew);
  }
  else
    *value = v;
  return true;
}

bool MidiMap::writeValue(quint64 holder, const QString& path, const QVariant& value)
{
  if(holder != 0)
    return false;
  if(path == triggerPath())
  {
    m_io.trigger();
    return true;
  }
  const auto id = controlOf(path);
  if(!id)
    return false;
  const Def& d = defs[*id];
  double v = 0.;
  if(value.typeId() == QMetaType::QString) // a choice, by its key
  {
    const int i = int(split(d.keys).indexOf(value.toString()));
    if(i < 0)
      return false;
    v = i;
  }
  else if(value.typeId() == QMetaType::Bool)
    v = value.toBool() ? 1. : 0.;
  else if(value.isValid())
  {
    v = value.toDouble();
    if(d.kind == Kind::Float && d.skew != 1. && d.max > d.min)
    {
      const double n = std::clamp((v - d.min) / (d.max - d.min), 0., 1.);
      v = d.min + (d.max - d.min) * std::pow(n, d.skew);
    }
  }
  else
    return false;
  m_io.write(*id, v);
  return true;
}
}
