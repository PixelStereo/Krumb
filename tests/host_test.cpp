// The host around Granola's processor: it plays a sound it was given, a MIDI
// note makes grains, outputs follow Outputs, nothing is out of range.
#include "../src/host.hpp"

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

int main()
{
  Host h;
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
  std::printf("ok\n");
}
