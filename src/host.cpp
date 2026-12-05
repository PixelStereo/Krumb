#include "host.hpp"

#include <algorithm>
#include <bit>
#include <random>
#include <cmath>

namespace app
{
std::shared_ptr<Sound> makeNoise(bool pink, int rate)
{
  auto sound = std::make_shared<Sound>();
  sound->name = pink ? "Pink noise" : "White noise";
  sound->rate = rate;
  auto& samples = sound->data.emplace_back(std::size_t(rate) * 8);
  std::mt19937 engine(0x4b52554du);
  const auto white = [&] { return double(engine()) / double(engine.max()) * 2. - 1.; };
  // Sum independently refreshed bands at octave-spaced intervals (Voss–McCartney).
  std::array<double, 16> bands;
  double sum = 0.;
  for(auto& band : bands)
    sum += band = white();
  for(std::size_t i = 0; i < samples.size(); ++i)
  {
    if(pink)
    {
      const auto band = std::countr_zero(i + 1);
      if(band < int(bands.size()))
      {
        sum -= bands[band];
        sum += bands[band] = white();
      }
      samples[i] = float((sum + white()) * 0.045);
    }
    else
      samples[i] = float(white() * 0.16);
  }
  sound->finish();
  return sound;
}

void Library::finish()
{
  views.clear();
  names.clear();
  for(auto& s : folder)
    names.push_back(s->name);
  for(std::size_t i = 0; i < folder.size(); i++)
  {
    auto& s = *folder[i];
    if(s.ptrs.empty())
      s.finish();
    halp::sound_view v;
    v.name = names[i];
    v.data = s.ptrs.data();
    v.frames = int64_t(s.frames());
    v.channels = s.channels();
    v.rate = int32_t(s.rate);
    v.status = halp::sound_status::ready;
    v.pins = &s.pins;
    v.requested = &s.requested;
    views.push_back(v);
  }
  for(const auto& sound : {file, whiteNoise, pinkNoise, capture})
    if(sound && sound->ptrs.empty())
      sound->finish();
}

std::shared_ptr<Sound> Library::singleSound(int source) const
{
  if(source == WhiteNoiseSource)
    return whiteNoise;
  if(source == PinkNoiseSource)
    return pinkNoise;
  if(source == CaptureSource)
    return capture;
  if(source == LiveSource)
    return {};
  return file;
}

bool Library::pinned() const
{
  if(live && live->pins.load(std::memory_order_acquire) > 0)
    return true;
  for(auto& s : folder)
    if(s->pins.load(std::memory_order_acquire) > 0)
      return true;
  return false;
}

Host::Host()
{
  for(int i = 0; i < Count; i++)
    m_values[i].store(float(defs[i].def));
  m_applied.fill(std::nanf(""));
  g = std::make_unique<Granola::Granola>();
  m_midi_in.reserve(4096);
  m_midi_now.reserve(4096);
  m_midi_rt.reserve(4096);
  g->inputs.midi.midi_messages.reserve(8192);
  setOutputs(2);
  g->outputs.audio.request_channels = [this](int n) { setOutputs(n); };
  g->send_message = [this](Granola::Granola::processor_to_ui m) {
    if(auto* h = std::get_if<Granola::Granola::playheads>(&m.message))
    {
      const int n = std::min<int>(h->count, heads);
      for(int i = 0; i < n; i++)
      {
        m_head_pos[i].store(h->pos[i], std::memory_order_relaxed);
        m_head_amp[i].store(h->amp[i], std::memory_order_relaxed);
      }
      if(std::unique_lock lock{m_visual_lock, std::try_to_lock}; lock)
      {
        for(int i = 0; i < n; ++i)
          m_visual_frame.grains[i] = {h->id[i], h->path[i], h->firstFrame[i],
                                      h->progress[i], h->seconds[i]};
        m_visual_frame.count = n;
      }
      m_head_count.store(n, std::memory_order_relaxed);
      m_scanning.store(h->scanning, std::memory_order_relaxed);
      m_scan.store(h->scan, std::memory_order_relaxed);
    }
    else if(auto* c = std::get_if<Granola::Granola::current_sound>(&m.message))
      m_current.store(c->index, std::memory_order_relaxed);
  };
  configure(48000);
}

Host::HeadMotionFrame Host::headMotions() const
{
  std::lock_guard lock{m_visual_lock};
  return m_visual_frame;
}

Granola::Granola::OutputRoute Host::outputRoute() const
{
  std::lock_guard lock{m_visual_lock};
  return m_output_route;
}

Host::~Host()
{
  // Release grain pins while the sound libraries still exist.
  g.reset();
}

void Host::reserveOutputs(int n)
{
  if(n > int(m_out.size()))
  {
    m_out.resize(n, std::vector<double>(block));
    m_out_ptrs.clear();
    for(auto& c : m_out)
      m_out_ptrs.push_back(c.data());
  }
}

void Host::setOutputs(int n)
{
  n = std::clamp(n, 1, 1024);
  reserveOutputs(n);
  g->outputs.audio.samples = m_out_ptrs.data();
  g->outputs.audio.channels = n;
  m_outputs.store(n, std::memory_order_relaxed);
}

bool Host::configure(double rate, int outputCapacity, int deviceChannels)
{
  if(!m_effects.prepare(int(rate), deviceChannels))
    return false;
  m_device_channels = deviceChannels;
  reserveOutputs(std::clamp(outputCapacity, 0, 1024));
  g->outputs.audio.samples = m_out_ptrs.data();
  m_rate = rate;
  applyParams();
  g->inputs.num_voices.update(*g);
  g->prepare({.rate = rate, .frames = block});
  g->last_output_route = {};
  {
    std::lock_guard lock{m_visual_lock};
    m_output_route = {};
  }
  takeLibrary();
  return true;
}

void Host::midi(uint8_t status, uint8_t d1, uint8_t d2)
{
  std::lock_guard lock{m_midi_lock};
  if(m_midi_in.size() < 4096)
    m_midi_in.push_back({status, d1, d2});
}

void Host::midiRealtime(uint8_t status, uint8_t d1, uint8_t d2) noexcept
{
  if(m_midi_rt.size() < 4096)
    m_midi_rt.push_back({status, d1, d2});
}

void Host::setLibrary(std::shared_ptr<Library> lib)
{
  lib->finish();
  std::lock_guard lock{m_lock};
  // The audio thread puts the library it leaves in m_trash: the room for it is
  // made here, so that it never allocates
  m_trash.reserve(m_trash.size() + 2);
  m_pending = std::move(lib);
  m_has_pending.store(true, std::memory_order_release);
}

void Host::collect()
{
  std::lock_guard lock{m_lock};
  std::erase_if(m_trash, [](const std::shared_ptr<Library>& l) {
    return !l->pinned() && l.use_count() == 1;
  });
}

void Host::takeLibrary() noexcept
{
  if(!m_has_pending.load(std::memory_order_acquire))
    return;
  std::unique_lock lock{m_lock, std::try_to_lock};
  if(!lock.owns_lock())
    return;
  if(m_lib)
    m_trash.push_back(std::move(m_lib)); // its sounds outlive the grains that pin them
  m_lib = std::move(m_pending);
  m_has_pending.store(false, std::memory_order_release);

  g->inputs.sounds.files = {std::span<const halp::sound_view>(m_lib->views), m_lib->folderPath, m_lib->generation};
}

void Host::applySound(int source) noexcept
{
  auto& s = g->inputs.sound.soundfile;
  const auto sound = m_lib ? m_lib->singleSound(source) : nullptr;
  const auto data = sound && sound->frames() ? sound->ptrs.data() : nullptr;
  if(s.data == data)
    return;
  if(data)
  {
    s.data = data;
    s.frames = int64_t(sound->frames());
    s.channels = sound->channels();
    s.rate = int32_t(sound->rate);
  }
  else
    s = {};
  g->inputs.sound.update(*g);
}

void Host::applyParams() noexcept
{
  auto& in = g->inputs;
  const auto v = [&](P p) { return m_values[p].load(std::memory_order_relaxed); };
  const auto choice = [&](P p, auto& field) {
    using E = std::decay_t<decltype(field.value)>;
    field.value = static_cast<E>(std::clamp(int(v(p)), 0, int(defs[p].max)));
  };

  const int source = int(v(Source));
  in.source.value = static_cast<decltype(in.source.value)>(source == FolderSource);
  g->live_input = source == LiveSource && m_lib ? m_lib->live.get() : nullptr;
  g->live_seconds = m_live_seconds.load(std::memory_order_relaxed);
  applySound(source);
  in.sound_file.value = std::to_string(int(v(FolderIndex)));
  choice(SoundOrder, in.order);
  choice(ScanFolder, in.scan_folder);
  in.src_channels.value = int(v(SrcChannels));
  in.channel_offset.value = int(v(ChannelOffset));

  in.playing.value = v(Continuous) > 0.5f;
  in.density.value = v(Density);
  in.dens_j.value = v(DensityDev);
  in.num_voices.value = int(v(MaxVoices));
  in.velocity.value = v(Velocity);
  in.low_note.value = int(v(LowNote));
  in.high_note.value = int(v(HighNote));
  {
    static constexpr halp::grid_value grids[] = {
        {}, halp::grid_value::note(1. / 64), halp::grid_value::note(1. / 32),
        halp::grid_value::note(1. / 16), halp::grid_value::note(1. / 8),
        halp::grid_value::note(1. / 4), halp::grid_value::note(1. / 2),
        halp::grid_value::note(1.), halp::grid_value::bars(1), halp::grid_value::bars(2),
        halp::grid_value::bars(4), halp::grid_value::seconds(0.1), halp::grid_value::seconds(0.25),
        halp::grid_value::seconds(0.5), halp::grid_value::seconds(1.), halp::grid_value::seconds(2.),
        halp::grid_value::seconds(4.)};
    in.quantize.value = grids[std::clamp(int(v(Quantize)), 0, 16)];
  }
  choice(QuantizeMode, in.quantize_mode);
  choice(OnMidi, in.on_midi);
  in.keep_time.value = v(KeepTime) > 0.5f;

  in.pos.value = v(Position);
  in.pos_j.value = v(PositionDev);
  in.scan.value = v(Scan);
  choice(ScanMode, in.scan_mode);
  in.dur.value = v(Duration);
  in.dur_j.value = v(DurationDev);
  choice(DurationMode, in.dur_mode);
  in.dur_time.value = v(DurationTime);
  in.sample_start.value = v(SampleStart);
  in.sample_end.value = v(SampleEnd);
  in.loopmode.value = v(Loop) > 0.5f;

  in.rate.value = v(Rate);
  in.rate_j.value = v(RateDev);
  in.rate_j_semitones.value = v(RateSemitones) > 0.5f;
  in.reverse_chance.value = v(Reverse);
  choice(Interp, in.interp_type);

  in.gain.value = v(Gain);
  in.gain_j.value = v(GainDev);
  in.spread.value = v(Spread);
  choice(ChannelMode, in.channel_mode);
  in.out_channels.value = int(v(OutChannels));
  in.output_position.value = v(OutputPosition);

  choice(WinMode, in.window_mode);
  in.win_coefs.value = {v(WinX), v(WinY)};

  // The controls that act when they change, as score tells them
  if(m_applied[MaxVoices] != v(MaxVoices))
  {
    in.num_voices.update(*g);
    m_applied[MaxVoices] = v(MaxVoices);
  }
  if(!m_playing_known || m_applied[Continuous] != v(Continuous))
  {
    in.playing.update(*g);
    m_applied[Continuous] = v(Continuous);
    m_playing_known = true;
  }
}

void Host::render(float* out, int frames, int channels) noexcept
{
  g->output_limit = std::clamp(channels, 1, int(Granola::Granola::max_outputs));
  std::fill(out, out + std::size_t(frames) * channels, 0.f);
  int done = 0;
  while(done < frames)
  {
    const int n = std::min(block, frames - done);
    takeLibrary();
    applyParams();

    if(m_midi_lock.try_lock())
    {
      m_midi_now.swap(m_midi_in);
      m_midi_in.clear();
      m_midi_lock.unlock();
    }
    auto& bus = g->inputs.midi.midi_messages;
    bus.clear();
    for(const auto& m : m_midi_now)
      bus.push_back(libremidi::message{{m[0], m[1], m[2]}, 0});
    m_midi_now.clear();
    for(const auto& m : m_midi_rt)
      bus.push_back(libremidi::message{{m[0], m[1], m[2]}, 0});
    m_midi_rt.clear();
    g->inputs.trig.value = m_trigger.exchange(false, std::memory_order_relaxed);

    const double tempo = std::clamp(double(m_values[Tempo].load(std::memory_order_relaxed)), 20., 300.);
    halp::tick_musical t;
    t.frames = n;
    t.tempo = tempo;
    t.signature = {4, 4};
    t.position_in_frames = m_frames_run;
    const double per_frame = tempo / 60. / m_rate;
    t.start_position_in_quarters = double(m_frames_run) * per_frame;
    t.end_position_in_quarters = double(m_frames_run + n) * per_frame;
    t.bar_at_start = std::floor(t.start_position_in_quarters / 4.) * 4.;
    t.bar_at_end = std::floor(t.end_position_in_quarters / 4.) * 4.;
    t.last_signature_change = 0.;

    const int outs = g->outputs.audio.channels;
    for(int c = 0; c < outs && c < int(m_out.size()); c++)
      std::fill_n(m_out[c].data(), n, 0.);
    (*g)(t);
    // Routing also follows grains reading a different file from the waveform.
    if(g->last_output_route != m_output_route)
      if(std::unique_lock lock{m_visual_lock, std::try_to_lock}; lock)
        m_output_route = g->last_output_route;

    const int made = std::min<int>(g->outputs.audio.channels, int(m_out.size()));
    float* o = out + std::size_t(done) * channels;
    for(int c = 0; c < std::min(made, channels); c++)
      for(int s = 0; s < n; s++)
        o[s * channels + c] = float(m_out[c][s]);
    // The mono engine source feeds both sides of the physical stereo pair.
    if(made == 1 && channels > 1)
      for(int s = 0; s < n; s++)
        o[s * channels + 1] = o[s * channels];

    m_effects.process(o, n, channels);

    const auto publish = [](std::atomic<float>& meter, float peak) {
      float previous = meter.load(std::memory_order_relaxed);
      while(peak > previous && !meter.compare_exchange_weak(previous, peak, std::memory_order_relaxed))
      {
      }
    };
    float peak = 0.f;
    for(int c = 0; c < channels; c++)
    {
      float channelPeak = 0.f;
      for(int s = 0; s < n; s++)
      {
        float& sample = o[s * channels + c];
        sample = std::isfinite(sample) ? sample : 0.f;
        channelPeak = std::max(channelPeak, std::abs(sample));
        sample = std::clamp(sample, -1.f, 1.f);
      }
      if(c < meteredOutputs)
        publish(m_output_peaks[c], channelPeak);
      peak = std::max(peak, channelPeak);
    }
    publish(m_peak, peak);

    m_frames_run += n;
    done += n;
  }
}
}
