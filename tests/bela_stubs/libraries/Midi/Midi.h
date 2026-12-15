#pragma once
// Stand-in for Bela's libraries/Midi: only what Bela/*.cpp uses. It never receives a message.

typedef unsigned char midi_byte_t;

typedef enum midiMessageType
{
  kmmNoteOff = 0,
  kmmNoteOn,
  kmmPolyphonicKeyPressure,
  kmmControlChange,
  kmmProgramChange,
  kmmChannelPressure,
  kmmPitchBend,
  kmmSystem,
  kmmNone,
  kmmAny,
} MidiMessageType;

class MidiChannelMessage
{
public:
  MidiMessageType getType() const { return kmmNone; }
  midi_byte_t getStatusByte() const { return 0; }
  int getChannel() const { return 0; }
  midi_byte_t getDataByte(unsigned int) const { return 0; }
};

class MidiParser
{
public:
  int numAvailableMessages() { return 0; }
  MidiChannelMessage getNextChannelMessage() { return {}; }
};

class Midi
{
public:
  void enableParser(bool) { }
  int readFrom(const char*) { return -1; }
  MidiParser* getParser() { return &parser; }

private:
  MidiParser parser;
};
