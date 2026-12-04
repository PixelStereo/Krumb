#include "fxpanel.hpp"
#include "host.hpp"

#include <QJsonArray>
#include <QMessageBox>
#include <QVBoxLayout>

namespace app
{
namespace
{
QString text(std::string_view value)
{
  return QString::fromUtf8(value.data(), qsizetype(value.size()));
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
  editor.enabled = effect->enabled();
  editor.fields.push_back({tr("Wet"), tr(" %"), 0., 100., effect->wet() * 100., 1.});
  int cutoff = -1, resonance = -1;
  for(std::size_t i = 0; i < effect->controls().size(); ++i)
  {
    const auto& control = effect->controls()[i];
    auto name = text(control.name);
    QString suffix;
    if(name == "cutoff" || name.endsWith("_Hz", Qt::CaseInsensitive))
      suffix = tr(" Hz");
    else if(name.endsWith("_dB", Qt::CaseInsensitive))
      suffix = tr(" dB");
    else if(name.endsWith("_ms", Qt::CaseInsensitive))
      suffix = tr(" ms");
    if(name.endsWith("_Hz", Qt::CaseInsensitive) || name.endsWith("_dB", Qt::CaseInsensitive)
       || name.endsWith("_ms", Qt::CaseInsensitive))
      name.chop(3);
    name.replace('_', ' ');
    if(!name.isEmpty())
      name[0] = name[0].toUpper();
    if(control.name == "cutoff") cutoff = int(i) + 1;
    if(control.name == "resonance") resonance = int(i) + 1;
    editor.fields.push_back({name, suffix, control.minimum, control.maximum, effect->value(i), control.step});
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
  m_host.effects().replace(m_effects);
  return true;
}

void FxPanel::removeEffect(int row)
{
  m_effects.erase(m_effects.begin() + row);
  m_host.effects().replace(m_effects);
}

void FxPanel::moveEffect(int row, int target)
{
  std::swap(m_effects[std::size_t(row)], m_effects[std::size_t(target)]);
  m_host.effects().replace(m_effects);
}

void FxPanel::setEffectEnabled(int row, bool enabled)
{
  m_effects[std::size_t(row)]->setEnabled(enabled);
}

void FxPanel::setEffectValue(int row, int field, double value)
{
  auto& effect = *m_effects[std::size_t(row)];
  if(field == 0)
    effect.setWet(float(value / 100.));
  else
    effect.setValue(std::size_t(field - 1), float(value));
}

QJsonObject FxPanel::state() const
{
  QJsonArray effects;
  for(const auto& effect : m_effects)
  {
    QJsonObject values;
    for(std::size_t i = 0; i < effect->controls().size(); ++i)
      values[text(effect->controls()[i].name)] = double(effect->value(i));
    effects.append(QJsonObject{{"kind", text(effect->model().key)}, {"enabled", effect->enabled()},
                               {"wet", double(effect->wet())}, {"values", values}});
  }
  return {{"enabled", m_enabled}, {"effects", effects}};
}

void FxPanel::restore(const QJsonObject& state)
{
  using namespace pxs::faust;
  Chain::List effects;
  const int channels = m_host.deviceChannels();
  std::size_t bytes{};
  for(const auto& entry : state.value("effects").toArray())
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
  }
  m_effects = std::move(effects);
  setEffectsEnabled(state.value("enabled").toBool(true));
  m_host.effects().replace(m_effects);
  m_view->refresh(0);
}
}
