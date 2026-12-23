// The host around Granola's processor: it plays a sound it was given, a MIDI
// note makes grains, outputs follow Outputs, nothing is out of range.
#include "../src/host.hpp"
#include "../src/spread.hpp"

#include <cmath>
#include <cstdio>

using namespace app;

static std::shared_ptr<Sound> sine(int channels)
{
  auto s = std::make_shared<Sound>();
  s->name = "sine";
  s->rate = 48000;
  s->data.assign(channels, std::vector<float>(48000));
  for(int c = 0; c < channels; c++)
    for(int i = 0; i < 48000; i++)
      s->data[c][i] = 0.3f * std::sin(2 * 3.14159265 * 220 * (c + 1) * i / 48000.);
  return s;
}

static double run(Host& h, int ch, int blocks, double* peak = nullptr)
{
  std::vector<float> out(512 * ch);
  double e = 0;
  for(int b = 0; b < blocks; b++)
  {
    h.render(out.data(), 512, ch);
    for(float x : out)
    {
      if(!std::isfinite(x) || std::abs(x) > 1.f)
        return -1;
      e += x * x;
      if(peak)
        *peak = std::max<double>(*peak, std::abs(x));
    }
  }
  return e;
}

#define CHECK(c, msg) do { if(!(c)) { std::printf("FAIL: %s\n", msg); return 1; } } while(0)

static void stableGrains(Host& host)
{
  host.set(Density, 1);
  host.set(DensityDev, 0);
  host.set(PositionDev, 0);
  host.set(DurationDev, 0);
  host.set(Reverse, 0);
  host.set(GainDev, 0);
}

int main()
{
  Host h;
  stableGrains(h);
  h.configure(48000);
  auto lib = std::make_shared<Library>();
  lib->file = sine(2);
  h.setLibrary(lib);
  h.set(Density, 4);
  h.set(Duration, 0.05);
  CHECK(run(h, 2, 200) > 1., "no sound from a file");

  h.set(Continuous, 0);
  run(h, 2, 400);
  CHECK(run(h, 2, 10) < 1e-9, "sound when Continuous is off");

  h.trigger();
  CHECK(run(h, 2, 50) > 0.1, "no grain from Trigger");

  h.midi(0x90, 60, 100);
  CHECK(run(h, 2, 100) > 0.1, "no grain from a MIDI note");
  h.midi(0x80, 60, 0);

  h.set(Continuous, 1);
  h.set(OutChannels, 6);
  CHECK(run(h, 6, 100) > 1., "no sound on 6 outputs");
  CHECK(h.outputs() == 6, "outputs not asked for");

  {
    Host routed;
    stableGrains(routed);
    routed.configure(48000, 4, 4);
    routed.setLibrary(lib);
    routed.set(Continuous, 0);
    routed.set(OutChannels, 8);
    routed.set(ChannelMode, ManualOutput);
    routed.set(OutputPosition, 0.5);
    routed.set(Spread, 1);
    run(routed, 4, 2);
    routed.trigger();
    CHECK(run(routed, 4, 25) > 0.1, "no sound from manually placed grain");
    const auto middle = routed.outputRoute();
    CHECK(middle.channels == 4 && middle.mode == ManualOutput, "manual routing must use the available outputs");
    CHECK(middle.pan.weight(0) == 0.f && middle.pan.weight(3) == 0.f
          && std::abs(middle.pan.weight(1) - std::sqrt(0.5f)) < 1e-5f
          && std::abs(middle.pan.weight(2) - std::sqrt(0.5f)) < 1e-5f, "manual midpoint must use equal-power panning");
    CHECK(routed.takeOutputPeak(0) == 0.f && routed.takeOutputPeak(3) == 0.f
          && routed.takeOutputPeak(1) > 0.f && routed.takeOutputPeak(2) > 0.f, "rendered channels must match the route");

    routed.set(OutputPosition, 1);
    routed.set(Spread, 2);
    routed.trigger();
    run(routed, 4, 25);
    const auto last = routed.outputRoute();
    CHECK(last.pan.weight(3) == 1.f && last.pan.weight(2) == 0.f, "full spread must target the chosen output");

    auto folder = std::make_shared<Library>();
    folder->folder = {sine(1), sine(2)};
    folder->folder[0]->name = "a.wav";
    folder->folder[1]->name = "b.wav";
    routed.setLibrary(folder);
    routed.set(Source, FolderSource);
    routed.set(SoundOrder, 3); // Alphabetical
    routed.set(ChannelMode, PerFileOutput);
    routed.trigger();
    run(routed, 4, 25);
    CHECK(routed.outputRoute().pan.weight(0) == 1.f, "the first file must route to the first output");
    routed.trigger();
    run(routed, 4, 25);
    CHECK(routed.currentFile() == 0 && routed.outputRoute().pan.weight(1) == 1.f,
          "output routing must follow grains from files other than the displayed waveform");
  }

  // Pitch at its lowest: the grains playing end, none starts, in any mode
  for(const auto [keepTime, quantize] : {std::pair{1, 0}, std::pair{0, 4}})
  {
    Host low;
    low.configure(48000);
    low.setLibrary(lib);
    low.set(KeepTime, keepTime);
    low.set(Quantize, quantize);
    run(low, 2, 200);
    low.set(Rate, 0.000001);
    run(low, 2, 200);
    CHECK(run(low, 2, 10) < 1e-9 && low.headCount() == 0, "a grain started at about no speed");
    low.set(Rate, 1);
    CHECK(run(low, 2, 200) > 1., "no sound once Pitch is back");
  }

  {
    Host timed;
    timed.configure(48000);
    timed.set(Tempo, 120);
    run(timed, 2, 1000);
    const double before = timed.quarters();
    timed.set(Tempo, 180);
    run(timed, 2, 1);
    const double moved = timed.quarters() - before;
    CHECK(std::abs(moved - 512 * 3. / 48000) < 1e-9, "a change of tempo must not move the grid");
  }

  h.set(Quantize, 4); // 1/8
  h.set(QuantizeMode, 1);
  CHECK(run(h, 2, 200) > 0.1, "no sound with Quantize");

  // A folder
  auto f = std::make_shared<Library>(*lib);
  f->folder = {sine(1), sine(2)};
  f->folder[0]->name = "a.wav";
  f->folder[1]->name = "b.wav";
  h.set(Source, 1);
  h.set(SoundOrder, 2);
  h.setLibrary(f);
  CHECK(run(h, 2, 200) > 0.1, "no sound from a folder");
  CHECK(h.currentFile() == 0, "folder source fell back to the single file");
  h.set(Source, FileSource);
  h.set(Quantize, 0);

  {
    Host meters;
    stableGrains(meters);
    auto sources = std::make_shared<Library>();
    sources->pinkNoise = makePinkNoise(48000);
    sources->capture = sine(1);
    meters.setLibrary(sources);
    meters.set(OutChannels, 1);
    meters.set(Density, 4);
    meters.set(Duration, 0.05);
    for(const int source : {PinkNoiseSource, CaptureSource})
    {
      meters.set(Source, source);
      CHECK(run(meters, 2, 100) > 0.1, "an alternate source is silent");
      const float left = meters.takeOutputPeak(0);
      CHECK(left > 0.f && left == meters.takeOutputPeak(1), "the duplicated mono output is not metered on both channels");
      CHECK(meters.takeOutputPeak(0) == 0.f, "the output peak is not reset when read");
      CHECK(meters.takePeak() > 0.f && meters.takePeak() == 0.f, "the aggregate peak is not reset when read");
    }
  }

  {
    Granola::LiveAudio ring{8, 2, 16};
    for(uint64_t frame = 0; frame < 24; ++frame)
      for(int channel = 0; channel < 2; ++channel)
        ring.write(frame, channel, float(frame + channel * 100));
    ring.publish(24);
    CHECK(ring.available(ring.end(), 1) == 8, "recent history length is wrong");
    CHECK(ring.sample(7, 0) == 0.f && ring.sample(23, 1) == 123.f,
          "an overwritten slot was returned as old audio");

    Host input;
    stableGrains(input);
    auto sources = std::make_shared<Library>();
    sources->live = std::make_shared<Granola::LiveAudio>(44100, 1, 44100);
    for(uint64_t frame = 0; frame < 22050; ++frame)
      sources->live->write(frame, 0, float(std::sin(double(frame) * 0.03)) * 0.2f);
    sources->live->publish(22050);
    input.setLibrary(sources);
    input.set(Source, LiveSource);
    input.set(Density, 4);
    input.set(DurationMode, 1);
    input.set(DurationTime, 0.08);
    CHECK(run(input, 2, 150) > 0.1, "live input at a different sample rate is silent");
    input.setLibrary(std::make_shared<Library>());
    CHECK(run(input, 2, 10) < 1e-9, "live input still plays after disarming");
    input.collect();
    CHECK(sources->live->pins.load() == 0, "disarmed live grains left pinned audio behind");
  }

  // A ramp encodes its sample index as amplitude. The visual path must match
  // the actual sample read, even when a backwards grain wraps across the region.
  {
    std::array<float, 1025> ramp;
    for(std::size_t i = 0; i < ramp.size(); ++i)
      ramp[i] = float(i) / 1024.f;
    const float* channels[] = {ramp.data()};
    for(bool wrap : {false, true})
      for(double rate : {-1., 1.})
      {
        Granola::Grain grain;
        Granola::Grain::Params params;
        params.source = {channels, 1, double(ramp.size())};
        params.start = 0.6875;
        params.duration = 0.125;
        params.region_start = 0.25;
        params.region_end = 0.75;
        params.rate = rate;
        params.wrap = wrap;
        grain.set(std::move(params));
        double first = grain.position();
        double change = 0.;
        while(grain.m_active)
        {
          const double playhead = grain.readPath().position(grain.progress());
          double sample{};
          double* out[] = {&sample};
          CHECK(grain.render(1, out, Granola::interpolation::linear) == 1, "grain failed to render");
          CHECK(std::abs(sample - playhead) < 1e-6, "playhead diverged from the sample being read");
          change = std::max(change, std::abs(playhead - first));
        }
        CHECK(change > 0.04, "playhead stayed at the launch position");
      }
  }

  {
    pxs::faust::Chain effects;
    for(const auto& model : pxs::faust::models)
    {
      auto effect = pxs::faust::Effect::create(model.key, 48000);
      CHECK(effect && !effect->controls().empty(), "a NyxMap effect is unavailable");
      effects.replace({effect});
      CHECK(effects.prepare(44100, 3), "effects did not prepare for all channels");
      float audio[] = {0.25f, -0.5f, 0.125f, -0.25f, 0.5f, 0.375f};
      effects.process(audio, 2, 3);
      CHECK(std::isfinite(audio[0]) && std::isfinite(audio[1]), "a NyxMap effect produced non-finite audio");
      CHECK(std::isfinite(audio[2]) && std::isfinite(audio[5]), "odd output did not stay finite");
    }
    auto width = pxs::faust::Effect::create("width", 48000);
    width->setValue(0, 0.f);
    effects.replace({width});
    float stereo[128]{};
    for(int i = 0; i < 100; ++i)
    {
      std::fill_n(stereo, 128, 0.f);
      stereo[0] = 0.5f;
      stereo[1] = -0.5f;
      effects.process(stereo, 64, 2);
    }
    CHECK(std::abs(stereo[0] - stereo[1]) < 0.01f, "Stereo width did not change the audio");
    auto multichannelWidth = pxs::faust::Effect::create("width", 48000, 5);
    multichannelWidth->setValue(0, 0.f);
    effects.replace({multichannelWidth});
    float surround[] = {0.5f, -0.5f, 0.4f, 0.2f, 0.25f};
    effects.process(surround, 1, 5);
    CHECK(surround[0] == 0.f && surround[1] == 0.f
          && std::abs(surround[2] - 0.3f) < 1e-6f && std::abs(surround[3] - 0.3f) < 1e-6f
          && surround[4] == 0.25f, "effects must process every pair and retain an unpaired output");
  }

  // Libraries swapped while it plays, as often as the panel can: the audio
  // thread's room for them is made by setLibrary, whatever the number
  for(int i = 0; i < 300; i++)
  {
    h.setLibrary(std::make_shared<Library>(*f));
    run(h, 2, 1);
    if(i % 7 == 0)
      h.collect();
  }
  CHECK(run(h, 2, 50) >= 0., "bad output after swapping libraries");
  // The picture of the deviations is what the grains do: the places the
  // heads are seen at stay within where the model says grains start and end
  {
    Host s;
    stableGrains(s);
    s.configure(48000);
    auto sl = std::make_shared<Library>();
    sl->file = sine(1);
    s.setLibrary(sl);
    s.set(Continuous, 1);
    s.set(Position, 0.3);
    s.set(PositionDev, 0.6);
    s.set(Duration, 0.12);
    s.set(DurationDev, 0.8);
    s.set(Density, 8);
    SpreadSettings st;
    st.place = 0.3;
    st.placeDev = 0.6;
    st.dur = 0.12;
    st.durDev = 0.8;
    GrainSpread model;
    model.compute(st, 200);
    int seen = 0, outside = 0;
    std::vector<double> hist(20, 0.);
    double lowest = 1, highest = 0;
    std::vector<float> out(512 * 2);
    for(int b = 0; b < 6000; b++)
    {
      s.render(out.data(), 512, 2);
      for(int i = 0; i < s.headCount(); i++)
      {
        const double x = s.headPos(i);
        seen++;
        hist[std::min(19, int(x * 20))] += 1.;
        lowest = std::min(lowest, x);
        highest = std::max(highest, x);
        if(x < model.startLo - 0.02 || x > model.endHi + 0.02)
          outside++;
      }
    }
    std::printf("heads %d outside the 95%% brackets %d (%.1f%%), seen %.3f..%.3f, model starts %.3f..%.3f ends %.3f..%.3f\n", seen, outside,
        100. * outside / std::max(seen, 1), lowest, highest, model.startLo, model.startHi, model.endLo, model.endHi);
    // How often each twentieth of the sound is read, against the picture's "brighter = more often"
    double covsum = 0., tv = 0.;
    std::vector<double> cov(20, 0.);
    for(int i = 0; i < 200; i++)
      cov[i / 10] += model.cover[std::size_t(i)], covsum += model.cover[std::size_t(i)];
    for(int i = 0; i < 20; i++)
      tv += 0.5 * std::abs(hist[i] / seen - cov[i] / covsum);
    std::printf("difference between how often it is read and the picture: %.3f\n", tv);
    CHECK(tv < 0.25, "the brightness does not follow how often the sound is read");
    CHECK(seen > 1000, "no heads seen");
    CHECK(outside < seen / 10, "grains read far outside where the picture says");
    CHECK(highest > model.endLo, "grains never reach where the picture says they end");
  }
  std::printf("ok\n");
}
