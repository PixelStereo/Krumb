#pragma once

#include "fx/effects.hpp"

#include <QJsonObject>
#include <QWidget>

class QCheckBox;
class QFormLayout;
class QListWidget;
class QPushButton;
class QScrollArea;

namespace app
{
class Host;

class FxPanel final : public QWidget
{
public:
  explicit FxPanel(Host& host, QWidget* parent = nullptr);

  QJsonObject state() const;
  void restore(const QJsonObject& state);

private:
  void publish(int selected);
  void showControls();
  void moveEffect(int delta);

  Host& m_host;
  fx::Chain::List m_effects;
  QCheckBox* m_enabled{};
  QListWidget* m_list{};
  QPushButton* m_add{};
  QPushButton* m_remove{};
  QPushButton* m_up{};
  QPushButton* m_down{};
  QScrollArea* m_scroll{};
};
}
