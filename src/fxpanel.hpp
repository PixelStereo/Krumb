#pragma once

#include <pxs/EffectsView.h>
#include <pxs/faust/Effects.h>

#include <QJsonObject>

namespace pxs::core::tree { class Parameter; }

namespace app
{
class Host;

class FxPanel final : public QWidget, private pxs::EffectsHost
{
public:
  explicit FxPanel(Host& host, QWidget* parent = nullptr);

  QJsonObject state() const;
  static QJsonObject withEffectIds(QJsonObject state);
  bool configureField(const QStringList& path, pxs::core::tree::Parameter& parameter) const;
  void writeField(const QStringList& path, const QJsonValue& value);
  std::function<void()> changed;
  void restore(const QJsonObject& state);
  void refresh();
  bool supportsOutputCount(int count) const;

private:
  bool effectsEnabled() const override { return m_enabled; }
  void setEffectsEnabled(bool enabled) override;
  int effectCount() const override { return int(m_effects.size()); }
  pxs::EffectEditor effect(int row) const override;
  std::vector<std::pair<QString, QString>> effectCatalog() const override;
  bool addEffect(const QString& key) override;
  void removeEffect(int row) override;
  void moveEffect(int row, int target) override;
  void setEffectEnabled(int row, bool enabled) override;
  void setEffectValue(int row, int field, double value) override;

  Host& m_host;
  pxs::faust::Chain::List m_effects;
  QStringList m_ids;
  pxs::EffectsView* m_view{};
  bool m_enabled{true};
};
}
