#pragma once

#include "params.hpp"

#include <pxs/Client.h>

#include <QPointer>
#include <QUrl>

#include <array>
#include <bitset>
#include <vector>

class QNetworkReply;

namespace app
{
class BelaRemote : public QObject
{
  Q_OBJECT

public:
  explicit BelaRemote(QObject* parent);
  void open(const QUrl& endpoint);
  void close();

  bool active() const { return m_active; }
  bool online() const { return m_online; }
  bool writable(P id) const { return m_online && (m_controls[id].access & 2); }
  double value(P id) const { return m_controls[id].value; }
  int folderSize() const;
  const auto& outputPeaks() const { return m_output_peaks; }
  bool set(P id, double value);
  void trigger();
  void note(int note, int velocity);

signals:
  void opened();
  void failed(const QString& reason);
  void updated();
  void availabilityChanged();

private:
  struct Control
  {
    double value{}, low{}, high{};
    int access{};
    unsigned writes{};
  };

  void apply(const pxs::oscquery::RemoteTree& tree, const std::array<Control, Count>& before);
  void poll();

  pxs::oscquery::Client m_client;
  QNetworkAccessManager m_http;
  QTimer m_timer;
  QPointer<QNetworkReply> m_request;
  QUrl m_endpoint;
  std::array<Control, Count> m_controls{};
  std::bitset<128> m_notes;
  std::vector<float> m_output_peaks;
  bool m_active{}, m_online{};
};

QString krumbAddress(P id);
}
