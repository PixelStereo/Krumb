#pragma once
// Where the grains of the current settings start, end and read, as Granola draws
// them for each grain: Position plus a deviation of N(0, d/4), Duration plus
// one the same (a part of the region) or times 2^(z d / 2) (a time), cut at
// the region's end or going round it, longer by the pitch with Keep time.
// Worked out on a fixed set of draws, so that the picture stands still.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <random>
#include <vector>

namespace app
{
struct SpreadSettings
{
  double place{0.};        // where grains start, in the region (Position, or where Scan has taken it), 0 to 1
  double placeDev{0.};     // Position Deviation
  bool folds{false};       // Scan moves the place: past the region's ends it goes round or back, as Scan mode says
  int foldMode{0};         // 0 straight, 1 loop, 2 ping-pong
  double regionLo{0.}, regionLen{1.}; // the region, as parts of the sound
  bool timed{false};       // Duration Mode Time
  double dur{0.1};         // Region mode: a part of the region
  double durPart{0.};      // Time mode: Duration Time, as a part of the sound
  double durDev{0.};
  bool keepTime{false};
  double rate{1.};         // Pitch
  double rateDev{0.};
  bool semitones{false};
  bool wrap{false};        // a grain that reaches the region's end goes on from its start
  double minLen{0.0002};   // the shortest grain, a part of the sound

  bool operator==(const SpreadSettings&) const = default;
};

struct GrainSpread
{
  // Per bin of the sound (0 to 1): the share of grains that read there, that start there, that end there
  std::vector<float> cover, starts, ends;
  // Where the middle 95 % of the starts and of the ends are, and the farthest of them (99.9 %), as parts of the sound
  double startLo{}, startHi{}, endLo{}, endHi{};
  double startMin{}, startMax{}, endMin{}, endMax{};
  double startMid{}, endMid{}; // for the settings without a deviation: where they are

  void compute(const SpreadSettings& s, int bins)
  {
    static const std::vector<std::array<float, 3>> draws = [] {
      std::mt19937 rng(20241203);
      std::normal_distribution<float> n(0.f, 1.f);
      std::vector<std::array<float, 3>> v(4096);
      for(auto& d : v)
        d = {n(rng), n(rng), n(rng)};
      return v;
    }();
    bins = std::max(bins, 1);
    cover.assign(std::size_t(bins), 0.f);
    starts.assign(std::size_t(bins), 0.f);
    ends.assign(std::size_t(bins), 0.f);
    std::vector<double> diff(std::size_t(bins) + 1, 0.), st, en;
    st.reserve(draws.size());
    en.reserve(draws.size());

    const double lo = s.regionLo, hi = s.regionLo + s.regionLen;
    const auto bin = [&](double x) { return std::clamp(int(x * bins), 0, bins - 1); };
    const auto cover_span = [&](double a, double b) {
      const int i = bin(a), j = bin(b);
      diff[std::size_t(i)] += 1.;
      diff[std::size_t(j) + 1] -= 1.;
    };

    for(const auto& z : draws)
    {
      // Where it starts, in the region
      double rel = s.place + (s.placeDev > 0. ? 0.25 * s.placeDev * z[0] : 0.);
      if(s.folds)
      {
        if(s.foldMode == 0)
          rel = std::clamp(rel, 0., 1.);
        else if(s.foldMode == 1)
          rel -= std::floor(rel);
        else
        {
          const double m = rel - 2. * std::floor(rel / 2.);
          rel = m <= 1. ? m : 2. - m;
        }
      }
      else
        rel = std::clamp(rel, 0., 1.);
      const double start = lo + rel * s.regionLen;

      // Its pitch, which Keep time makes it read as much more
      double rate = s.rate;
      if(s.rateDev > 0.)
      {
        const double dev = 0.25 * s.rateDev * z[2];
        rate = s.semitones ? s.rate * std::exp2(std::round(dev * 24.) / 12.)
                           : std::max(s.rate + dev, s.rate / 16.);
      }

      // How much of the sound it reads
      double len;
      if(s.timed)
        len = s.durPart * (s.durDev > 0. ? std::exp2(std::clamp(z[1] * s.durDev * 0.5, -4., 4.)) : 1.);
      else
        len = (s.dur + (s.durDev > 0. ? 0.25 * s.durDev * z[1] : 0.)) * s.regionLen;
      if(s.keepTime)
        len *= std::abs(rate);
      len = std::max(len, s.minLen);

      double end = start + len;
      if(s.wrap)
      {
        len = std::min(len, s.regionLen);
        end = start + len;
        if(end > hi)
        {
          end = lo + (end - hi);
          cover_span(start, hi);
          cover_span(lo, end);
        }
        else
          cover_span(start, end);
      }
      else
      {
        end = std::min(end, hi);
        cover_span(start, std::max(end, start));
      }
      st.push_back(start);
      en.push_back(end);
      starts[std::size_t(bin(start))] += 1.f;
      ends[std::size_t(bin(end))] += 1.f;
    }

    const float n = float(draws.size());
    double run = 0.;
    for(int i = 0; i < bins; i++)
    {
      run += diff[std::size_t(i)];
      cover[std::size_t(i)] = float(run) / n;
      starts[std::size_t(i)] /= n;
      ends[std::size_t(i)] /= n;
    }
    const auto percentile = [](std::vector<double>& v, double q) {
      std::sort(v.begin(), v.end());
      return v[std::min(v.size() - 1, std::size_t(q * double(v.size())))];
    };
    startLo = percentile(st, 0.025);
    startHi = percentile(st, 0.975);
    startMin = percentile(st, 0.001);
    startMax = percentile(st, 0.999);
    startMid = percentile(st, 0.5);
    endLo = percentile(en, 0.025);
    endHi = percentile(en, 0.975);
    endMin = percentile(en, 0.001);
    endMax = percentile(en, 0.999);
    endMid = percentile(en, 0.5);
  }
};
}
