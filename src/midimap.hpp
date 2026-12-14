#pragma once
#include "params.hpp"

#include <pxs/core/interaction/describe.h>
#include <pxs/core/interaction/runner.h>
#include <pxs/Midi.h>

#include <QObject>

#include <functional>

namespace app
{
using pxs::core::interaction::Interaction;
using InteractionEvent = pxs::core::interaction::Event;
using pxs::core::interaction::Runner;
using InteractionSource = pxs::core::interaction::Source;
using InteractionStage = pxs::core::interaction::Stage; // one filter of a chain
using InteractionTelemetry = pxs::core::interaction::Telemetry;
using pxs::core::interaction::Takeover;

//! A MIDI controller on a control, as pxs does it everywhere: an interaction of the pxs-core runner (a MIDI source, its chain of
//! filters, the control as target), learned from the first controller that is moved. The runner is stepped by the window's timer,
//! the controls are written through `write` on that thread.
class MidiMap : public QObject, private pxs::core::interaction::Host
{
  Q_OBJECT
public:
  struct Io
  {
    std::function<double(P)> read;        // a control's value now
    std::function<void(P, double)> write; // set it (the panel follows, OSC is told)
    std::function<void()> trigger;        // Trigger
  };
  explicit MidiMap(Io io, QObject* parent = nullptr);
  ~MidiMap() override;

  // What a mapping drives: a control by its address in the tree, or Trigger
  static QString pathOf(P id);
  static QString triggerPath();
  static std::optional<P> controlOf(const QString& path);
  static QString labelOf(const QString& path);

  // The controllers, heard on whichever thread; `thru` sees each event first (the notes of the keyboard)
  void setThru(std::function<void(const InteractionEvent&)> thru) { m_thru = std::move(thru); }
  void setWanted(bool on) { m_inputs.setWanted(on); }
  bool hasInputs() const { return !m_inputs.open().isEmpty(); }

  // Learning: the next controller that moves drives the control
  void arm(const QString& path);
  void disarm();
  bool armed() const { return !m_pending.isEmpty(); }
  QString pending() const { return m_pending; }

  // Each tick of the window: the chains step, a controller that was learned becomes a mapping
  void tick(double dt);

  // A controller that is mapped (a pad, a note): what it plays is not a note of the keyboard
  bool claims(const InteractionEvent& e) const;
  std::vector<Interaction> list() const { return m_runner.interactions(); }
  bool setEnabled(quint64 id, bool on);
  bool setChain(quint64 id, const std::vector<InteractionStage>& chain);
  bool remove(quint64 id);
  void clear();
  bool telemetry(quint64 id, InteractionTelemetry* out) const;

  QJsonObject toJson() const;
  bool load(const QJsonObject& doc, QString* error); // all of it or nothing
  Runner& runner() { return m_runner; }

signals:
  void changed();               // the mapping list was replaced or resized
  void fieldsEdited();          // an existing mapping was edited in the panel
  void learnedAs(quint64 id);   // a controller was learned

private:
  bool info(std::uint64_t holder, const std::string& path, pxs::core::interaction::Info* out) const override;
  bool read(std::uint64_t holder, const std::string& path, double* value) const override;
  bool write(std::uint64_t holder, const std::string& path, const pxs::core::Value& value) override;

  Io m_io;
  Runner m_runner;
  pxs::midi::Inputs m_inputs;
  std::function<void(const InteractionEvent&)> m_thru;
  QString m_pending;
};
}
