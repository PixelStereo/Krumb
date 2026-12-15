#pragma once
// Every control of Granola, declared once with the ranges and defaults of the
// original: the processor reads them, the panel draws them, OSC / OSCQuery,
// the presets and the projects go by their addresses.
#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace app
{
enum SoundSource { FileSource, FolderSource, PinkNoiseSource, CaptureSource, LiveSource };

enum class Kind { Float, Int, Bool, Choice };
enum OutputMode { RandomOutput, CircularOutput, PerFileOutput, ManualOutput };

enum P : int
{
  // Sound
  Source, FolderIndex, SoundOrder, ScanFolder, SrcChannels, ChannelOffset,
  // Play
  Continuous, Density, DensityDev, MaxVoices, Velocity, LowNote, HighNote,
  Quantize, QuantizeMode, OnMidi, KeepTime, Tempo,
  // Grain
  Position, PositionDev, Scan, ScanMode, Duration, DurationDev, DurationMode, DurationTime,
  SampleStart, SampleEnd, Loop,
  // Pitch
  Rate, RateDev, RateSemitones, Reverse, Interp,
  // Output
  Gain, GainDev, Spread, ChannelMode, OutChannels, OutputPosition,
  // Window
  WinMode, WinX, WinY,
  Count
};

// The deviation parameter of a control, when its dial has one.
constexpr P deviationOf(P id)
{
  switch(id)
  {
    case Density: return DensityDev;
    case Position: return PositionDev;
    case Duration: return DurationDev;
    case Rate: return RateDev;
    case Gain: return GainDev;
    default: return Count;
  }
}

struct Def
{
  P id;
  const char* address;  // without the leading /
  const char* label;
  const char* section;  // Sound, Play, Grain, Pitch, Output, Window
  Kind kind;
  double min, max, def;
  int decimals;
  double skew;           // value = min + (max - min) * n^skew on a knob
  const char* keys;      // a Choice: its keys, comma separated
  const char* labels;    // and what is shown
  const char* help;
};

//! What a number is in, shown after it (the controls that are a fraction or a count have none)
constexpr const char* unitOf(P id) noexcept
{
  switch(id)
  {
    case Tempo: return " BPM";
    case DurationTime: return " s";
    case Density:
    case Rate:
    case Scan:
    case Gain: return " \u00d7";
    default: return "";
  }
}

inline constexpr Def defs[Count] = {
  {Source, "sound/source", "Source", "Sound", Kind::Choice, 0, LiveSource, 0, 0, 1, "file,folder,pink-noise,capture,live", "File,Folder,Pink noise,Capture,Live input", "Select a file, folder, noise source or audio capture"},
  {FolderIndex, "sound/file", "Sound in folder", "Sound", Kind::Int, 0, 4095, 0, 0, 1, nullptr, nullptr, "The file of the folder that plays, by its number"},
  {SoundOrder, "sound/order", "Sound order", "Sound", Kind::Choice, 0, 6, 0, 0, 1, "single,random,shuffle,alphabetical,pingpong,randomwalk,bynote",
      "Single file,Random,Shuffle,Alphabetical,Ping-pong,Random walk,By MIDI note", "Which file of the folder each grain plays"},
  {ScanFolder, "sound/scan_in_folder", "Scan in folder", "Sound", Kind::Choice, 0, 2, 0, 0, 1, "restart,continue,perfile", "Restart,Continue,Per file",
      "With a folder, where Scan goes on when another file plays"},
  {SrcChannels, "sound/channels", "Channels", "Sound", Kind::Int, 0, 8, 0, 0, 1, nullptr, nullptr, "How many channels of the sound the grains read, 0 for all of them"},
  {ChannelOffset, "sound/offset", "Offset", "Sound", Kind::Int, 0, 7, 0, 0, 1, nullptr, nullptr, "The first channel of the sound the grains read"},

  {Continuous, "play/continuous", "Continuous", "Play", Kind::Bool, 0, 1, 1, 0, 1, nullptr, nullptr, "Plays grains by itself, as often as Density says"},
  {Density, "play/density", "Density", "Play", Kind::Float, 0, 256, 8, 3, 3, nullptr, nullptr, "How often grains start: 1 starts one as the last one ends, 2 twice as often, 0 none"},
  {DensityDev, "play/density/deviation", "Density deviation", "Play", Kind::Float, 0, 1, 0.30, 2, 1, nullptr, nullptr, "How irregular the time between grains is"},
  {MaxVoices, "play/max_voices", "Max voices", "Play", Kind::Int, 0, 256, 128, 0, 1, nullptr, nullptr, "The most grains that may play at once"},
  {Velocity, "play/velocity", "Velocity", "Play", Kind::Float, 0, 1, 1, 2, 1, nullptr, nullptr, "How much MIDI velocity sets the level of the grains"},
  {LowNote, "play/low_note", "Low note", "Play", Kind::Int, 0, 127, 48, 0, 1, nullptr, nullptr, "The MIDI note that plays from the start of the region"},
  {HighNote, "play/high_note", "High note", "Play", Kind::Int, 0, 127, 72, 0, 1, nullptr, nullptr, "The MIDI note that plays the last part of the region"},
  {Quantize, "play/quantize", "Quantize", "Play", Kind::Choice, 0, 16, 0, 0, 1,
      "none,1/64,1/32,1/16,1/8,1/4,1/2,1,1bar,2bars,4bars,0.1s,0.25s,0.5s,1s,2s,4s",
      "None,1/64,1/32,1/16,1/8,1/4,1/2,1 note,1 bar,2 bars,4 bars,0.1 s,0.25 s,0.5 s,1 s,2 s,4 s", "Starts grains only on this grid"},
  {QuantizeMode, "play/quantize_mode", "Quantize mode", "Play", Kind::Choice, 0, 3, 0, 0, 1, "chord,burst,subdivide,skip", "Chord,Burst,Subdivide,Skip",
      "With Quantize, how grains fall on the grid"},
  {OnMidi, "play/on_midi", "On MIDI", "Play", Kind::Choice, 0, 5, 2, 0, 1, "nothing,trigger,triggerpitch,setpitch,setposition,triggerposition",
      "Nothing,Trigger,Trigger and set pitch,Set pitch,Set position,Trigger and set position", "What MIDI notes do"},
  {KeepTime, "play/keep_time", "Keep time", "Play", Kind::Bool, 0, 1, 0, 0, 1, nullptr, nullptr, "Keeps the length of the grains and their pace the same at any pitch"},
  {Tempo, "play/tempo", "Tempo", "Play", Kind::Float, 20, 300, 120, 1, 1, nullptr, nullptr, "The tempo, for Quantize in notes and bars"},

  {Position, "grain/position", "Position", "Grain", Kind::Float, 0, 1, 0.34, 2, 1, nullptr, nullptr, "Where in the sound grains start, in the region"},
  {PositionDev, "grain/position/deviation", "Position deviation", "Grain", Kind::Float, 0, 1, 0.40, 2, 1, nullptr, nullptr, "How far each grain's start strays around Position"},
  {Scan, "grain/scan", "Scan", "Grain", Kind::Float, -2, 2, 0, 2, 1, nullptr, nullptr, "Moves Position through the sound by itself, 1 at the sound's speed"},
  {ScanMode, "grain/scan_mode", "Scan mode", "Grain", Kind::Choice, 0, 2, 1, 0, 1, "straight,loop,pingpong", "Straight,Loop,PingPong", "What Scan does at the end of the region"},
  {Duration, "grain/duration", "Duration", "Grain", Kind::Float, 0, 1, 0.1, 3, 3, nullptr, nullptr, "How long each grain is in Region mode, a part of the region"},
  {DurationDev, "grain/duration/deviation", "Duration deviation", "Grain", Kind::Float, 0, 1, 0.50, 2, 1, nullptr, nullptr, "How much the length of each grain varies"},
  {DurationMode, "grain/duration_mode", "Duration mode", "Grain", Kind::Choice, 0, 1, 0, 0, 1, "region,time", "Region,Time", "Whether grains last a part of the region or a time"},
  {DurationTime, "grain/duration_time", "Time", "Grain", Kind::Float, 0.0005, 30, 0.1, 4, 4, nullptr, nullptr, "How long each grain is in Time mode, in seconds"},
  {SampleStart, "grain/start", "Start", "Grain", Kind::Float, 0, 1, 0, 3, 1, nullptr, nullptr, "Where the part of the sound that plays begins"},
  {SampleEnd, "grain/end", "End", "Grain", Kind::Float, 0, 1, 1, 3, 1, nullptr, nullptr, "Where the part of the sound that plays ends"},
  {Loop, "grain/wrap", "Wrap at end", "Grain", Kind::Bool, 0, 1, 0, 0, 1, nullptr, nullptr, "A grain that reaches the end of the region goes on from its start"},

  {Rate, "pitch/pitch", "Pitch", "Pitch", Kind::Float, 0.000001, 10, 1, 3, 4, nullptr, nullptr, "How fast grains read the sound: 1 as recorded, 2 an octave up. Under 0.01 no grain starts"},
  {RateDev, "pitch/pitch/deviation", "Pitch deviation", "Pitch", Kind::Float, 0, 1, 0, 2, 1, nullptr, nullptr, "How much the pitch of each grain varies"},
  {RateSemitones, "pitch/semitones", "Semitones", "Pitch", Kind::Bool, 0, 1, 0, 0, 1, nullptr, nullptr, "Pitch Deviation picks whole semitones"},
  {Reverse, "pitch/backwards", "Backwards", "Pitch", Kind::Float, 0, 1, 0.50, 2, 1, nullptr, nullptr, "How likely each grain is to play backwards"},
  {Interp, "pitch/interpolation", "Interpolation", "Pitch", Kind::Choice, 0, 2, 2, 0, 1, "none,linear,cubic", "None,Linear,Cubic", "How the sound is read between its samples"},

  {Gain, "output/gain", "Gain", "Output", Kind::Float, 0, 4, 0.5, 2, 2, nullptr, nullptr, "The output level, 1 as loud as the sound itself"},
  {GainDev, "output/gain/deviation", "Gain deviation", "Output", Kind::Float, 0, 1, 0.20, 2, 1, nullptr, nullptr, "How much quieter some grains are, down to -24 dB"},
  {Spread, "output/spread", "Channel spread", "Output", Kind::Float, 0, 2, 1, 2, 1, nullptr, nullptr, "0 in all outputs alike, 1 panned between two, 2 in a single one"},
  {ChannelMode, "output/channel_mode", "Channel mode", "Output", Kind::Choice, 0, ManualOutput, RandomOutput, 0, 1, "random,circular,perfile,manual", "Random,Circular,Per file,Manual", "How each grain is placed among the outputs"},
  {OutChannels, "output/outputs", "Outputs", "Output", Kind::Int, 0, 64, 2, 0, 1, nullptr, nullptr, "How many outputs the grains are spread over, limited by the active audio device. 0 follows the number of source channels."},
  {OutputPosition, "output/position", "Output position", "Output", Kind::Float, 0, 1, 0.5, 3, 1, nullptr, nullptr, "In Manual mode, from the first output to the last"},

  {WinMode, "window/shape", "Window", "Window", Kind::Choice, 0, 2, 0, 0, 1, "beta,cos,kuma", "Beta,Cos,Kuma", "The family of fade shapes of each grain"},
  {WinX, "window/x", "Tilt", "Window", Kind::Float, 0, 1, 0.5, 2, 1, nullptr, nullptr, "Where the window peaks"},
  {WinY, "window/y", "Sharpness", "Window", Kind::Float, 0, 1, 0.05, 2, 1, nullptr, nullptr, "From flat to narrow"},
};

// Parse the declared keys once, outside the audio callback.
inline const std::vector<std::string>& choiceKeys(P id)
{
  static const auto keys = [] {
    std::array<std::vector<std::string>, Count> result;
    for(const auto& d : defs)
    {
      if(!d.keys)
        continue;
      std::string_view rest{d.keys};
      while(!rest.empty())
      {
        const auto comma = rest.find(',');
        result[d.id].emplace_back(rest.substr(0, comma));
        rest.remove_prefix(comma == rest.npos ? rest.size() : comma + 1);
      }
    }
    return result;
  }();
  return keys[id];
}

inline std::optional<int> choiceIndex(P id, std::string_view key)
{
  const auto& keys = choiceKeys(id);
  const auto it = std::find(keys.begin(), keys.end(), key);
  if(it == keys.end())
    return {};
  return int(it - keys.begin());
}
}
