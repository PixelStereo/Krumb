#include "osc.hpp"
#include "host.hpp"
#include "tree_control.hpp"

#include <pxs/core/net/loop.h>
#include <pxs/core/net/server.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <future>
#include <stdexcept>
#include <string>
#include <thread>

namespace bela
{
namespace
{
namespace pxs = pxs::core;
namespace net = pxs::net;
using pxs::Value;

void declare(pxs::tree::Tree& tree, app::Host& host, unsigned outputs,
             bool hasSample, unsigned folderSize, bool hasLive)
{
  using Type = pxs::tree::Parameter::Type;
  const auto sourceAvailable = [=](int source) {
    switch(source)
    {
      case app::FileSource: return hasSample;
      case app::FolderSource: return folderSize != 0;
      case app::PinkNoiseSource: return true;
      case app::LiveSource: return hasLive;
      default: return false;
    }
  };
  for(const auto& def : app::defs)
  {
    auto parameter = app::treeControl(
        def.id, [&host](app::P id) { return host.get(id); },
        [&host, sourceAvailable](app::P id, double value) {
          if(id != app::Source || sourceAvailable(int(value)))
            host.set(id, value);
        },
        app::BelaLimits{outputs, folderSize});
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
}

struct Osc::Service
{
  Service(app::Host& host, unsigned oscPort, unsigned queryPort, unsigned outputs,
          bool hasSample, unsigned folderSize, bool hasLive)
  {
    std::promise<void> started;
    auto ready = started.get_future();
    thread = std::thread([=, &host, this, started = std::move(started)]() mutable {
      bool reported = false;
      try
      {
        // A tree belongs to the thread that made it: the network is built,
        // served and destroyed here.
        net::Loop loop;
        pxs::tree::Tree tree;
        declare(tree, host, outputs, hasSample, folderSize, hasLive);
        net::OscService service{loop, tree, "Krumb Bela"};
        service.log = [](const std::string& text) { fprintf(stderr, "Krumb: %s\n", text.c_str()); };

        net::ServiceOptions options;
        options.oscPort = oscPort;
        options.httpPort = queryPort;
        options.bindAddress = "0.0.0.0";
        // A taken port is replaced by a free one; krumb.conf asks for these.
        if(!service.start(options) || service.oscPort() != oscPort || service.httpPort() != queryPort)
          throw std::runtime_error("cannot listen on the OSC and OSCQuery ports");

        // Posted: it also stops a loop which has not reached run() yet, and
        // is dropped once the loop is gone.
        quit = [post = loop.poster(), &loop] { post([&loop] { loop.stop(); }); };
        reported = true;
        started.set_value();
        loop.run();
      }
      catch(const std::exception& error)
      {
        if(reported)
          fprintf(stderr, "Krumb: network stopped: %s\n", error.what());
        else
          started.set_exception(std::current_exception());
      }
    });

    try
    {
      ready.get();
    }
    catch(...)
    {
      thread.join();
      throw;
    }
  }

  ~Service()
  {
    quit();
    thread.join();
  }

  std::function<void()> quit;
  std::thread thread;
};

Osc::Osc(app::Host& host, unsigned oscPort, unsigned queryPort, unsigned outputs,
         bool hasSample, unsigned folderSize, bool hasLive)
    : service{std::make_unique<Service>(host, oscPort, queryPort, outputs, hasSample, folderSize, hasLive)}
{
}

Osc::~Osc() = default;
}
