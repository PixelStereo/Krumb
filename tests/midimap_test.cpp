// A controller that is learned drives a control through the pxs runner: no hardware, the events are made here
#include "midimap.hpp"
#include "tree_control.hpp"

#include <QCoreApplication>
#include <QJsonObject>

#include <cmath>
#include <cstdio>

using namespace app;

static int failures = 0;
#define CHECK(x) do { if(!(x)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

static InteractionEvent cc(int number, double value)
{
  InteractionEvent e;
  e.source = InteractionSource::Midi;
  e.port = "test";
  e.channel = 1;
  e.message = pxs::interaction::MidiMessageKind::ControlChange;
  e.number = number;
  e.value = value;
  return e;
}

int main(int argc, char** argv)
{
  QCoreApplication a(argc, argv);
  // Same native descriptors on desktop and Bela, with Bela hardware limits.
  std::array<double, Count> values{};
  const auto read = [&](P id) { return values[id]; };
  const auto write = [&](P id, double v) { values[id] = v; };
  for(const Def& d : defs)
  {
    values[d.id] = d.def;
    auto control = treeControl(d.id, read, write);
    CHECK(control->info().type == controlType(d.kind));
    if(d.kind == Kind::Choice)
    {
      CHECK(control->info().choices.size() == std::size_t(d.max + 1));
      for(const auto& key : choiceKeys(d.id))
      {
        CHECK(control->setValue(pxs::core::Value(key)));
        const auto v = control->value();
        CHECK(v.get<std::string>() && *v.get<std::string>() == key);
      }
      CHECK(!choiceIndex(d.id, "unknown"));
    }
  }
  CHECK(treeControl(OutChannels, read, write)->info().min == 0);
  const BelaLimits bela{4, 0};
  auto outputs = treeControl(OutChannels, read, write, bela);
  CHECK(outputs->info().min == 1 && outputs->info().max == 4);
  auto folder = treeControl(FolderIndex, read, write, bela);
  CHECK(folder->info().access == pxs::core::tree::ParamInfo::Read);
  CHECK(treeControl(FolderIndex, read, write, BelaLimits{4, 6})->info().max == 5);
  auto tempo = treeControl(Tempo, read, write, bela);
  CHECK(tempo->setNumber(123.) && values[Tempo] == 123.);

  double density = 1., gain = 0.5;
  int quantize = 0, triggers = 0;
  MidiMap m(MidiMap::Io{[&](P id) { return id == Density ? density : id == Quantize ? double(quantize) : gain; },
      [&](P id, double v) {
        if(id == Density) density = v;
        else if(id == Quantize) quantize = int(std::lround(v));
        else gain = v;
      },
      [&] { triggers++; }});
  const auto learn = [&](const QString& path, const InteractionEvent& e) {
    m.arm(path);
    CHECK(m.armed());
    for(int i = 0; i < 20; i++)
    {
      m.runner().feed(e);
      m.tick(0.05);
    }
    CHECK(!m.armed());
  };

  learn(MidiMap::pathOf(Density), cc(7, 0.5));
  CHECK(m.list().size() == 1);
  m.runner().feed(cc(7, 0.5));
  m.tick(0.05);
  m.tick(0.05);
  // The dial bends its range by 3: half way along the dial is 256 * 0.5^3
  CHECK(std::abs(density - 32.) < 0.5);
  m.runner().feed(cc(7, 1.));
  m.tick(0.05);
  CHECK(std::abs(density - 256.) < 0.5);

  // A choice by its index: the middle of the fader is a middle item of the 17 of Quantize
  learn(MidiMap::pathOf(Quantize), cc(8, 0.5));
  m.runner().feed(cc(8, 0.5));
  m.tick(0.05);
  CHECK(quantize >= 7 && quantize <= 9);

  // One controller for a control: learning the same control again replaces its mapping
  learn(MidiMap::pathOf(Density), cc(9, 0.5));
  CHECK(m.list().size() == 2);

  // Trigger is an action: it fires when the controller crosses the middle
  learn(MidiMap::triggerPath(), cc(10, 1.));
  m.runner().feed(cc(10, 0.));
  m.tick(0.05);
  m.runner().feed(cc(10, 1.));
  m.tick(0.05);
  CHECK(triggers >= 1);

  // The mapping goes to a project and comes back
  const auto doc = m.toJson();
  MidiMap again(MidiMap::Io{[](P) { return 0.; }, [](P, double) {}, [] {}});
  QString why;
  CHECK(again.load(doc, &why));
  CHECK(again.list().size() == m.list().size());
  QJsonObject bad;
  bad["interaction_graph"] = QJsonObject{{"nodes", 3}};
  CHECK(!again.load(bad, &why));
  CHECK(again.list().size() == m.list().size()); // all or nothing

  std::printf(failures ? "midimap: %d failure(s)\n" : "midimap: ok\n", failures);
  return failures ? 1 : 0;
}
