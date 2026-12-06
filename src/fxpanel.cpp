#include "fxpanel.hpp"
#include "host.hpp"

#include <pxs/core/tree/parameter.h>

#include <QJsonArray>
#include <QMessageBox>
#include <QVBoxLayout>
#include <QUuid>

#include <algorithm>

namespace app
{
namespace
{
QString text(std::string_view value)
{
  return QString::fromUtf8(value.data(), qsizetype(value.size()));
}

std::string oscQueryUnit(std::string_view unit)
{
  if(unit == "Hz") return "time.hz";
  if(unit == "ms") return "time.ms";
  if(unit == "dB") return "gain.db-raw";
  return {};
}

pxs::core::tree::DisplayScale displayScale(const pxs::faust::Control& control)
{
  using Scale = pxs::core::tree::DisplayScale;
  return control.scale == pxs::faust::ControlScale::Logarithmic ? Scale::Logarithmic : Scale::Linear;
}
}

FxPanel::FxPanel(Host& host, QWidget* parent) : QWidget(parent), m_host(host)
{
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  m_view = new pxs::EffectsView(*this, this);
  layout->addWidget(m_view);
}

void FxPanel::refresh()
{
  m_view->refresh();
}

bool FxPanel::supportsOutputCount(int count) const
{
  using namespace pxs::faust;
  return Chain::memoryFor(m_effects, count) <= Chain::memoryBudget;
}

void FxPanel::setEffectsEnabled(bool enabled)
{
  m_enabled = enabled;
  m_host.effects().setEnabled(enabled);
  if(changed) changed();
}

std::vector<std::pair<QString, QString>> FxPanel::effectCatalog() const
{
  std::vector<std::pair<QString, QString>> catalog;
  for(const auto& model : pxs::faust::models)
    catalog.emplace_back(text(model.key), text(model.name));
  return catalog;
}

pxs::EffectEditor FxPanel::effect(int row) const
{
  const auto effect = m_effects[std::size_t(row)];
  pxs::EffectEditor editor;
  editor.name = text(effect->model().name);
  editor.id = m_ids.at(row);
  editor.enabled = effect->enabled();
  editor.takeOutputPeak = [effect] { return effect->takeOutputPeak(); };
  editor.fields.push_back({tr("Wet"), tr(" %"), 0., 100., effect->wet() * 100., 1.});
  int cutoff = -1, resonance = -1;
  for(std::size_t i = 0; i < effect->controls().size(); ++i)
  {
    const auto& control = effect->controls()[i];
    auto name = text(control.name);
    const auto unit = text(control.unit);
    const auto suffix = unit.isEmpty() ? QString{} : QStringLiteral(" ") + unit;
    const auto nameSuffix = QStringLiteral("_") + unit;
    if(!unit.isEmpty() && name.endsWith(nameSuffix, Qt::CaseInsensitive))
      name.chop(nameSuffix.size());
    name.replace('_', ' ');
    if(!name.isEmpty())
      name[0] = name[0].toUpper();
    if(control.name == "cutoff") cutoff = int(i) + 1;
    if(control.name == "resonance") resonance = int(i) + 1;
    editor.fields.push_back({name, suffix, control.minimum, control.maximum, effect->value(i),
                             control.step, displayScale(control)});
  }
  const int rate = int(m_host.rate());
  if(effect->model().plot != pxs::faust::Plot::None)
  {
    editor.maximumHz = effect->responseMaximumHz(rate);
    editor.response = [effect, rate] { return effect->frequencyResponse(rate); };
    if(cutoff >= 0 && resonance >= 0)
      editor.handles.push_back({cutoff, resonance, 0., true});
    else if(effect->model().plot == pxs::faust::Plot::Equalizer)
    {
      for(std::size_t i = 0; i < effect->controls().size(); ++i)
      {
        const auto key = effect->controls()[i].name;
        const double frequency = key == "bass_dB" ? 200. : key == "mid_dB" ? 1000.
                                 : std::min(5000., rate * .4);
        editor.handles.push_back({-1, int(i) + 1, frequency, false});
      }
    }
  }
  return editor;
}

bool FxPanel::addEffect(const QString& key)
{
  using namespace pxs::faust;
  if(m_effects.size() >= Chain::maxEffects)
    return false;
  const auto model = key.toStdString();
  const int channels = m_host.deviceChannels();
  if(Chain::memoryFor(m_effects, channels) + Effect::memoryFor(model, channels) > Chain::memoryBudget)
  {
    QMessageBox::information(this, tr("Effects"),
        tr("This effect would exceed the memory available to the chain at the current output count."));
    return false;
  }
  auto effect = Effect::create(model, int(m_host.rate()), channels);
  if(!effect)
    return false;
  m_effects.push_back(std::move(effect));
  m_ids.push_back(QUuid::createUuid().toString(QUuid::WithoutBraces));
  m_host.effects().replace(m_effects);
  if(changed) changed();
  return true;
}

void FxPanel::removeEffect(int row)
{
  m_effects.erase(m_effects.begin() + row);
  m_ids.removeAt(row);
  m_host.effects().replace(m_effects);
  if(changed) changed();
}

void FxPanel::moveEffect(int row, int target)
{
  if(row < target)
    std::rotate(m_effects.begin() + row, m_effects.begin() + row + 1, m_effects.begin() + target + 1);
  else
    std::rotate(m_effects.begin() + target, m_effects.begin() + row, m_effects.begin() + row + 1);
  m_ids.move(row, target);
  m_host.effects().replace(m_effects);
  if(changed) changed();
}

void FxPanel::setEffectEnabled(int row, bool enabled)
{
  m_effects[std::size_t(row)]->setEnabled(enabled);
  if(changed) changed();
}

void FxPanel::setEffectValue(int row, int field, double value)
{
  auto& effect = *m_effects[std::size_t(row)];
  if(field == 0)
    effect.setWet(float(value / 100.));
  else
    effect.setValue(std::size_t(field - 1), float(value));
  if(changed) changed();
}

QJsonObject FxPanel::state() const
{
  QJsonArray effects;
  for(std::size_t row = 0; row < m_effects.size(); ++row)
  {
    const auto& effect = m_effects[row];
    QJsonObject values;
    for(std::size_t i = 0; i < effect->controls().size(); ++i)
      values[text(effect->controls()[i].name)] = double(effect->value(i));
    effects.append(QJsonObject{{"id", m_ids.at(qsizetype(row))}, {"kind", text(effect->model().key)}, {"enabled", effect->enabled()},
                               {"wet", double(effect->wet())}, {"values", values}});
  }
  return {{"enabled", m_enabled}, {"effects", effects}};
}

bool FxPanel::configureField(const QStringList& path, pxs::core::tree::Parameter& parameter) const
{
  if(path.value(2) == "wet")
  {
    parameter.range(0., 1.).step(0.01);
    return true;
  }
  const auto row = m_ids.indexOf(path.value(1).mid(1));
  if(row >= 0 && path.value(2) == "values")
    for(const auto& control : m_effects[std::size_t(row)]->controls())
      if(text(control.name) == path.value(3))
      {
        parameter.range(control.minimum, control.maximum).step(control.step)
                 .unit(oscQueryUnit(control.unit)).displayScale(displayScale(control));
        return true;
      }
  return false;
}

void FxPanel::writeField(const QStringList& path, const QJsonValue& value)
{
  if(path == QStringList{"enabled"})
    setEffectsEnabled(value.toBool());
  else
  {
    const auto row = m_ids.indexOf(path.value(1).mid(1));
    if(row < 0)
      return;
    if(path.value(2) == "enabled")
      setEffectEnabled(int(row), value.toBool());
    else if(path.value(2) == "wet")
      setEffectValue(int(row), 0, value.toDouble() * 100.);
    else if(path.value(2) == "values")
    {
      const auto& controls = m_effects[std::size_t(row)]->controls();
      for(std::size_t i = 0; i < controls.size(); ++i)
        if(text(controls[i].name) == path.value(3))
          setEffectValue(int(row), int(i) + 1, value.toDouble());
    }
  }
  refresh();
}

QJsonObject FxPanel::withEffectIds(QJsonObject state)
{
  const QUuid idNamespace("6acdcfc3-1b7a-4aeb-a110-3d685635aab8");
  QJsonArray effects;
  QStringList ids;
  for(const auto item : state.value("effects").toArray())
  {
    auto effect = item.toObject();
    auto id = QUuid::fromString(effect.value("id").toString());
    if(id.isNull() || ids.contains(id.toString(QUuid::WithoutBraces)))
      id = QUuid::createUuidV5(idNamespace, QByteArray::number(effects.size()) + ':' + effect.value("kind").toString().toUtf8());
    const auto key = id.toString(QUuid::WithoutBraces);
    ids.push_back(key);
    effect["id"] = key;
    effects.append(effect);
  }
  state["effects"] = effects;
  return state;
}

void FxPanel::restore(const QJsonObject& state)
{
  using namespace pxs::faust;
  Chain::List effects;
  QStringList ids;
  const int channels = m_host.deviceChannels();
  std::size_t bytes{};
  for(const auto& entry : withEffectIds(state).value("effects").toArray())
  {
    if(effects.size() == Chain::maxEffects)
      break;
    const auto data = entry.toObject();
    const auto kind = data.value("kind").toString().toStdString();
    bytes += Effect::memoryFor(kind, channels);
    if(bytes > Chain::memoryBudget)
    {
      QMessageBox::warning(this, tr("Effects"),
          tr("The saved effects chain is too large for the current number of outputs. Reduce the output count and reopen the project."));
      return;
    }
    auto effect = Effect::create(kind, int(m_host.rate()), channels);
    if(!effect)
      continue;
    effect->setEnabled(data.value("enabled").toBool(true));
    effect->setWet(float(data.value("wet").toDouble(effect->wet())));
    const auto values = data.value("values").toObject();
    for(std::size_t i = 0; i < effect->controls().size(); ++i)
      effect->setValue(i, float(values.value(text(effect->controls()[i].name)).toDouble(effect->value(i))));
    effects.push_back(std::move(effect));
    ids.push_back(data.value("id").toString());
  }
  m_effects = std::move(effects);
  m_ids = std::move(ids);
  setEffectsEnabled(state.value("enabled").toBool(true));
  m_host.effects().replace(m_effects);
  if(changed) changed();
  m_view->refresh(0);
}
}
