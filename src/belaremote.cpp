#include "belaremote.hpp"

#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <algorithm>
#include <cmath>

namespace app
{
namespace
{
QString rootFor(const pxs::core::oscquery::RemoteTree& tree)
{
  return tree.find("/play/density") ? QStringLiteral("/") : QStringLiteral("/krumb/");
}
}

BelaRemote::BelaRemote(pxs::core::net::Loop& loop, QObject* parent)
    : QObject{parent}
    , m_client{loop}
{
  m_timer.setInterval(750);
  connect(&m_timer, &QTimer::timeout, this, &BelaRemote::poll);
  connect(&m_client, &pxs::oscquery::Client::failed, this, [this](const QString& reason) {
    if(!m_active)
      emit failed(reason);
    else if(m_online)
    {
      m_online = false;
      emit availabilityChanged();
    }
  });
  connect(&m_client, &pxs::oscquery::Client::ready, this, [this] {
    const auto& tree = m_client.tree();
    m_prefix = rootFor(tree);
    if(!m_client.oscPort() || !tree.find(address(defs[Density].address).toStdString()) || !tree.find(address("play/trigger").toStdString()))
    {
      emit failed(tr("This OSCQuery endpoint does not expose a Krumb engine."));
      return;
    }
    const bool reconnecting = m_active;
    m_active = m_online = true;
    apply(tree, m_controls);
    m_timer.start();
    if(reconnecting)
      emit updated();
    else
      emit opened();
  });
}

void BelaRemote::open(const QUrl& endpoint)
{
  close();
  m_endpoint = endpoint;
  for(const auto& def : defs)
    m_controls[def.id] = {def.def, def.min, def.max};
  m_client.open(endpoint.host(), quint16(endpoint.port(9001)));
}

void BelaRemote::close()
{
  m_timer.stop();
  m_output_peaks.clear();
  if(m_request)
  {
    disconnect(m_request, nullptr, this, nullptr);
    m_request->abort();
    m_request->deleteLater();
    m_request.clear();
  }
  for(std::size_t note = 0; note < m_notes.size(); ++note)
    if(m_notes.test(note))
      m_client.write(address("midi/note"), pxs::core::ValueList{int(note), 0});
  m_notes.reset();
  m_client.close();
  m_active = m_online = false;
}

int BelaRemote::folderSize() const
{
  const auto& folder = m_controls[FolderIndex];
  return folder.access & 2 ? int(folder.high) + 1 : 0;
}

bool BelaRemote::set(P id, double value)
{
  if(!writable(id))
    return false;
  auto& control = m_controls[id];
  value = std::clamp(value, control.low, control.high);
  pxs::core::Value argument(value);
  if(defs[id].kind == Kind::Choice)
    argument = pxs::core::Value(choiceKeys(id).at(int(value)));
  else if(defs[id].kind == Kind::Bool)
    argument = pxs::core::Value(value > 0.5);

  if(!m_client.write(address(defs[id].address), pxs::core::ValueList{argument}))
    return false;
  control.value = value;
  ++control.writes;
  return true;
}

void BelaRemote::trigger()
{
  if(m_online)
    m_client.write(address("play/trigger"), pxs::core::ValueList{});
}

void BelaRemote::note(int note, int velocity)
{
  if(note >= 0 && note < 128 && (m_online || (!velocity && m_notes.test(note)))
     && m_client.write(address("midi/note"), pxs::core::ValueList{note, velocity}))
    m_notes.set(note, velocity > 0);
}

void BelaRemote::apply(const pxs::core::oscquery::RemoteTree& tree, const std::array<Control, Count>& before)
{
  m_output_peaks.clear();
  for(int output = 1; output <= 64; ++output)
  {
    const auto* node = tree.find((m_prefix + QStringLiteral("meters/output/%1").arg(output)).toStdString());
    if(!node || node->value.empty())
      break;
    m_output_peaks.push_back(float(std::clamp(node->value.at(0).number().value_or(0.), 0., 128.)));
  }
  m_timer.setInterval(m_output_peaks.empty() ? 750 : 150);

  for(const auto& def : defs)
  {
    auto& control = m_controls[def.id];
    const auto* node = tree.find(address(def.address).toStdString());
    if(!node || node->value.empty())
    {
      control.access = 0;
      continue;
    }

    control.access = node->access;
    const pxs::core::tree::ArgRange none;
    const auto& range = node->range.empty() ? none : node->range.front();
    control.low = std::clamp(range.min ? range.min->number().value_or(def.min) : def.min, def.min, def.max);
    control.high = std::clamp(range.max ? range.max->number().value_or(def.max) : def.max, control.low, def.max);
    if(before[def.id].writes != control.writes)
      continue;

    const auto& value = node->value.front();
    if(def.kind == Kind::Choice)
    {
      if(const std::string* key = value.get<std::string>())
        if(const auto index = choiceIndex(def.id, *key))
          control.value = *index;
    }
    else if(def.kind == Kind::Bool)
    {
      if(const bool* on = value.get<bool>())
        control.value = *on;
      else
        control.value = value.number().value_or(0.) != 0.;
    }
    else if(const auto number = value.number())
      control.value = std::clamp(*number, control.low, control.high);
  }
}

void BelaRemote::poll()
{
  if(m_request)
    return;
  if(m_client.state() == pxs::oscquery::Client::State::Failed)
    m_client.open(m_endpoint.host(), quint16(m_endpoint.port()));
  if(m_client.state() != pxs::oscquery::Client::State::Ready)
    return;
  auto url = m_endpoint;
  // Read the controls in a single request to keep polling inexpensive on Bela.
  url.setPath("/");
  QNetworkRequest request{url};
  request.setTransferTimeout(1500);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
  auto* reply = m_http.get(request);
  m_request = reply;
  connect(reply, &QNetworkReply::finished, this, [this, reply, before = m_controls] {
    m_request.clear();
    reply->deleteLater();
    pxs::core::oscquery::RemoteTree tree;
    const bool loaded = reply->error() == QNetworkReply::NoError && tree.load(reply->readAll().toStdString());
    if(loaded)
      m_prefix = rootFor(tree);
    const bool online = loaded && tree.find(address(defs[Density].address).toStdString());
    if(online)
      apply(tree, before);
    if(m_online != online)
    {
      m_online = online;
      emit availabilityChanged();
    }
    if(online)
      emit updated();
  });
}
}
