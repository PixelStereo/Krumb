#include "fxpanel.hpp"
#include "host.hpp"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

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
  layout->setContentsMargins(8, 8, 8, 8);

  auto* header = new QHBoxLayout;
  m_enabled = new QCheckBox(tr("Enable effects"));
  m_enabled->setChecked(true);
  connect(m_enabled, &QCheckBox::toggled, this, [this](bool on) { m_host.effects().setEnabled(on); });
  auto* outputs = new QLabel(tr("Outputs 1–2"));
  outputs->setObjectName("caption");
  header->addWidget(m_enabled, 1);
  header->addWidget(outputs);
  layout->addLayout(header);

  m_list = new QListWidget;
  m_list->setMaximumHeight(150);
  connect(m_list, &QListWidget::currentRowChanged, this, [this] { showControls(); });
  connect(m_list, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
    const int row = m_list->row(item);
    if(row >= 0 && row < int(m_effects.size()))
      m_effects[std::size_t(row)]->setEnabled(item->checkState() == Qt::Checked);
  });
  layout->addWidget(m_list);

  auto* actions = new QHBoxLayout;
  m_add = new QPushButton(tr("Add effect…"));
  auto* menu = new QMenu(m_add);
  for(const auto& model : fx::models)
    menu->addAction(text(model.name), this, [this, key = model.key] {
      if(m_effects.size() >= fx::Chain::maxEffects)
        return;
      if(auto effect = fx::Effect::create(key, int(m_host.rate())))
      {
        m_effects.push_back(std::move(effect));
        publish(int(m_effects.size()) - 1);
      }
    });
  m_add->setMenu(menu);
  m_remove = new QPushButton(tr("Remove"));
  connect(m_remove, &QPushButton::clicked, this, [this] {
    const int row = m_list->currentRow();
    if(row >= 0 && row < int(m_effects.size()))
    {
      m_effects.erase(m_effects.begin() + row);
      publish(std::min(row, int(m_effects.size()) - 1));
    }
  });
  m_up = new QPushButton(QStringLiteral("↑"));
  m_up->setAccessibleName(tr("Move effect up"));
  connect(m_up, &QPushButton::clicked, this, [this] { moveEffect(-1); });
  m_down = new QPushButton(QStringLiteral("↓"));
  m_down->setAccessibleName(tr("Move effect down"));
  connect(m_down, &QPushButton::clicked, this, [this] { moveEffect(1); });
  actions->addWidget(m_add, 1);
  actions->addWidget(m_remove);
  actions->addWidget(m_up);
  actions->addWidget(m_down);
  layout->addLayout(actions);

  m_scroll = new QScrollArea;
  m_scroll->setWidgetResizable(true);
  m_scroll->setFrameShape(QFrame::NoFrame);
  layout->addWidget(m_scroll, 1);
  showControls();
}

void FxPanel::moveEffect(int delta)
{
  const int row = m_list->currentRow();
  const int target = row + delta;
  if(row < 0 || target < 0 || target >= int(m_effects.size()))
    return;
  std::swap(m_effects[std::size_t(row)], m_effects[std::size_t(target)]);
  publish(target);
}

void FxPanel::publish(int selected)
{
  m_host.effects().replace(m_effects);
  const QSignalBlocker blocker(m_list);
  m_list->clear();
  for(const auto& effect : m_effects)
  {
    auto* item = new QListWidgetItem(text(effect->model().name), m_list);
    item->setCheckState(effect->enabled() ? Qt::Checked : Qt::Unchecked);
  }
  m_list->setCurrentRow(selected);
  showControls();
}

void FxPanel::showControls()
{
  const int row = m_list->currentRow();
  const bool selected = row >= 0 && row < int(m_effects.size());
  m_add->setEnabled(m_effects.size() < fx::Chain::maxEffects);
  m_remove->setEnabled(selected);
  m_up->setEnabled(selected && row > 0);
  m_down->setEnabled(selected && row + 1 < int(m_effects.size()));
  auto* contents = new QWidget;
  auto* form = new QFormLayout(contents);
  if(selected)
  {
    const auto effect = m_effects[std::size_t(row)];
    auto* wet = new QDoubleSpinBox;
    wet->setRange(0, 100);
    wet->setDecimals(0);
    wet->setSuffix(tr(" %"));
    wet->setValue(effect->wet() * 100.);
    wet->setKeyboardTracking(false);
    connect(wet, &QDoubleSpinBox::valueChanged, this, [effect](double value) { effect->setWet(float(value / 100.)); });
    form->addRow(tr("Wet"), wet);
    const auto& controls = effect->controls();
    for(std::size_t i = 0; i < controls.size(); ++i)
    {
      const auto& control = controls[i];
      auto* field = new QDoubleSpinBox;
      const double step = control.step > 0.f ? control.step : 0.01;
      field->setDecimals(std::clamp(int(std::ceil(-std::log10(step) - 1e-5)), 0, 5));
      field->setRange(control.minimum, control.maximum);
      field->setSingleStep(step);
      field->setValue(effect->value(i));
      field->setKeyboardTracking(false);
      connect(field, &QDoubleSpinBox::valueChanged, this, [effect, i](double value) { effect->setValue(i, float(value)); });
      form->addRow(text(control.name), field);
    }
  }
  m_scroll->setWidget(contents);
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
  return {{"enabled", m_enabled->isChecked()}, {"effects", effects}};
}

void FxPanel::restore(const QJsonObject& state)
{
  fx::Chain::List effects;
  for(const auto& entry : state.value("effects").toArray())
  {
    if(effects.size() == fx::Chain::maxEffects)
      break;
    const auto data = entry.toObject();
    auto effect = fx::Effect::create(data.value("kind").toString().toStdString(), int(m_host.rate()));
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
  const bool enabled = state.value("enabled").toBool(true);
  m_enabled->setChecked(enabled);
  m_host.effects().setEnabled(enabled);
  publish(m_effects.empty() ? -1 : 0);
}
}
