#include "osc.hpp"
#include "host.hpp"

#include <pxs/core/tree/oscquery_server.h>

#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <mutex>
#include <sstream>
#include <system_error>
#include <thread>

namespace bela
{
namespace
{
namespace pxs = pxs::core;
using pxs::Value;

class Socket
{
public:
  explicit Socket(int fd) : fd{fd} {}
  ~Socket() { if(fd >= 0) close(fd); }
  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;
  int get() const { return fd; }

private:
  int fd;
};

int openSocket(int type, unsigned port)
{
  const int fd = socket(AF_INET, type | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if(fd < 0)
    throw std::system_error(errno, std::generic_category(), "socket");
  if(type == SOCK_STREAM)
  {
    const int reuse = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
  }
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(port);
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  if(bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0
     || (type == SOCK_STREAM && listen(fd, 8) < 0))
  {
    const auto error = errno;
    close(fd);
    throw std::system_error(error, std::generic_category(), "port " + std::to_string(port));
  }
  return fd;
}

bool ready(int fd, short events, int timeout)
{
  pollfd descriptor{fd, events, 0};
  return poll(&descriptor, 1, timeout) > 0 && (descriptor.revents & events);
}

std::vector<std::string> choices(const app::Def& def)
{
  std::vector<std::string> keys;
  if(def.keys)
  {
    std::istringstream input{def.keys};
    for(std::string key; std::getline(input, key, ',');)
      keys.push_back(std::move(key));
  }
  return keys;
}

Value parameterValue(const app::Def& def, double value, const std::vector<std::string>& keys)
{
  switch(def.kind)
  {
    case app::Kind::Bool: return Value(value > 0.5);
    case app::Kind::Int: return Value(int(value));
    case app::Kind::Choice: return Value(keys.at(std::size_t(value)));
    case app::Kind::Float: return Value(value);
  }
  return {};
}

void declare(pxs::tree::Tree& tree, app::Host& host, unsigned outputs,
             bool hasSample, unsigned folderSize, bool hasLive)
{
  using Type = pxs::tree::Parameter::Type;
  const auto sourceAvailable = [=](int source) {
    switch(source)
    {
      case app::FileSource: return hasSample;
      case app::FolderSource: return folderSize != 0;
      case app::WhiteNoiseSource:
      case app::PinkNoiseSource: return true;
      case app::LiveSource: return hasLive;
      default: return false;
    }
  };
  for(const auto& def : app::defs)
  {
    const auto type = def.kind == app::Kind::Float ? Type::Float
                      : def.kind == app::Kind::Int ? Type::Int
                      : def.kind == app::Kind::Bool ? Type::Bool : Type::Choice;
    auto keys = choices(def);
    auto parameter = std::make_unique<pxs::tree::Parameter>(def.address, def.label, type);
    if(type == Type::Choice)
      parameter->choices(keys);
    else if(def.id == app::OutChannels)
      parameter->range(1, outputs);
    else if(def.id == app::FolderIndex)
      parameter->range(0, folderSize ? folderSize - 1 : 0);
    else if(type != Type::Bool)
      parameter->range(def.min, def.max);

    if(def.id == app::FolderIndex && !folderSize)
      parameter->readOnly();

    const double defaultValue = def.id == app::Source || def.id == app::OutChannels
                                  ? host.get(def.id) : def.def;
    parameter->byDefault(parameterValue(def, defaultValue, keys));
    parameter->bind(
        [&host, def, keys] { return parameterValue(def, host.get(def.id), keys); },
        [&host, id = def.id, keys, sourceAvailable](const Value& value) {
          if(const auto* key = value.get<std::string>(); !keys.empty() && key)
          {
            const auto match = std::find(keys.begin(), keys.end(), *key);
            if(match != keys.end() && (id != app::Source || sourceAvailable(int(match - keys.begin()))))
              host.set(id, match - keys.begin());
          }
          else if(const auto number = value.number(); id != app::Source && number && std::isfinite(*number))
            host.set(id, *number);
        });
    tree.add(std::string{"/"} + def.address, std::move(parameter)).description = def.help;
  }

  for(unsigned channel = 0; channel < outputs; ++channel)
  {
    auto meter = std::make_unique<pxs::tree::Parameter>("peak", "Output peak", Type::Float);
    meter->range(0., 128.).readOnly();
    meter->bind([&host, channel] { return Value(double(host.takeOutputPeak(int(channel)))); }, {});
    tree.add("/meters/output/" + std::to_string(channel + 1), std::move(meter));
  }

  tree.addAction("/play/trigger", "N", [&host](const pxs::ValueList& args) {
    if(!args.empty() && (args.size() != 1 || !args.front().isNil()))
      return false;
    host.trigger();
    return true;
  }, "Plays one grain");

  tree.addAction("/midi/note", "ii", [&host](const pxs::ValueList& args) {
    if(args.size() != 2)
      return false;
    const auto note = args[0].number();
    const auto velocity = args[1].number();
    if(!note || !velocity || !std::isfinite(*note) || !std::isfinite(*velocity))
      return false;
    const auto pitch = uint8_t(std::clamp(*note, 0., 127.));
    const auto vel = uint8_t(std::clamp(*velocity, 0., 127.));
    host.midi(vel ? 0x90 : 0x80, pitch, vel);
    return true;
  }, "MIDI note and velocity. Velocity zero releases the note.");
}

using Clock = std::chrono::steady_clock;

bool waitFor(int fd, short events, Clock::time_point deadline)
{
  const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
  return left.count() > 0 && ready(fd, events, int(left.count()));
}

std::string readRequest(int fd, Clock::time_point deadline)
{
  std::array<char, 2048> buffer;
  std::string request;
  while(request.size() < 8192 && waitFor(fd, POLLIN, deadline))
  {
    const auto size = recv(fd, buffer.data(), buffer.size(), 0);
    if(size <= 0)
      break;
    request.append(buffer.data(), size);
    if(const auto end = request.find("\r\n\r\n"); end != request.npos && end <= 8192)
      return request.substr(0, request.find("\r\n"));
  }
  return {};
}

void writeResponse(int fd, std::string_view method, const pxs::tree::HttpAnswer& answer,
                   Clock::time_point deadline)
{
  std::string_view reason = "Bad Request";
  switch(answer.status)
  {
    case 200: reason = "OK"; break;
    case 204: reason = "No Content"; break;
    case 404: reason = "Not Found"; break;
    case 405: reason = "Method Not Allowed"; break;
  }
  std::string response = "HTTP/1.1 " + std::to_string(answer.status) + " " + std::string{reason}
                         + "\r\nConnection: close\r\nContent-Type: application/json\r\n"
                           "Access-Control-Allow-Origin: *\r\n"
                           "Access-Control-Allow-Methods: GET, HEAD, OPTIONS\r\n"
                           "Content-Length: " + std::to_string(answer.body.size()) + "\r\n\r\n";
  if(method != "HEAD")
    response += answer.body;
  std::string_view pending{response};
  while(!pending.empty() && waitFor(fd, POLLOUT, deadline))
  {
    const auto sent = send(fd, pending.data(), pending.size(), MSG_NOSIGNAL);
    if(sent <= 0)
      break;
    pending.remove_prefix(sent);
  }
}
}

struct Osc::Service
{
  Service(app::Host& host, unsigned oscPort, unsigned queryPort, unsigned outputs,
          bool hasSample, unsigned folderSize, bool hasLive)
      : udp{openSocket(SOCK_DGRAM, oscPort)}, http{openSocket(SOCK_STREAM, queryPort)}
  {
    declare(tree, host, outputs, hasSample, folderSize, hasLive);
    info.name = "Krumb Bela";
    info.oscPort = oscPort;
    receive = std::jthread([this](std::stop_token stop) { receiveOsc(stop); });
    query = std::jthread([this](std::stop_token stop) { serveQuery(stop); });
  }

  void receiveOsc(std::stop_token stop)
  {
    std::array<uint8_t, 65536> packet;
    while(!stop.stop_requested())
    {
      if(!ready(udp.get(), POLLIN, 50))
        continue;
      const auto bytes = recv(udp.get(), packet.data(), packet.size(), 0);
      if(bytes <= 0)
        continue;
      std::vector<pxs::osc::Message> messages;
      if(pxs::osc::decode(packet.data(), bytes, messages))
      {
        const std::lock_guard lock{treeLock};
        for(auto& message : messages)
        {
          if(message.address.starts_with("/krumb/"))
            message.address.erase(0, 6);
          tree.apply(message);
        }
      }
    }
  }

  void serveQuery(std::stop_token stop)
  {
    while(!stop.stop_requested())
    {
      if(!ready(http.get(), POLLIN, 50))
        continue;
      const Socket client{accept4(http.get(), nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC)};
      if(client.get() < 0)
        continue;
      const auto deadline = Clock::now() + std::chrono::seconds{1};
      std::istringstream line{readRequest(client.get(), deadline)};
      std::string method, target, version;
      pxs::tree::HttpAnswer answer{400, {}};
      if(line >> method >> target >> version && (version == "HTTP/1.0" || version == "HTTP/1.1"))
      {
        const std::lock_guard lock{treeLock};
        answer = pxs::tree::answerRequest(tree, info, method, target);
      }
      writeResponse(client.get(), method, answer, deadline);
    }
  }

  Socket udp, http;
  pxs::tree::Tree tree;
  pxs::tree::ServerInfo info;
  std::mutex treeLock;
  std::jthread receive, query;
};

Osc::Osc(app::Host& host, unsigned oscPort, unsigned queryPort, unsigned outputs,
         bool hasSample, unsigned folderSize, bool hasLive)
    : service{std::make_unique<Service>(host, oscPort, queryPort, outputs, hasSample, folderSize, hasLive)}
{
}

Osc::~Osc() = default;
}
