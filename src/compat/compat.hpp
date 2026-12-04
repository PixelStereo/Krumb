#pragma once
// The little of avendish (halp), libossia, libremidi and rnd that the Granola
// processor uses, so that it builds here as it is in score, without Boost.
// Pieces of halp (sound_view, sound_pin, grid, tick_musical) are copied from
// avendish, GPL-3.0-or-later.
#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <random>
#include <ratio>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#define halp_meta(...)
#define halp_flag(...)
#define clang_buggy_consteval constexpr

// A combo box of an enum: its choices in order, the first argument is the name
#define halp__enum_combobox(NAME, INIT, ...)                       \
  enum enum_type                                                   \
  {                                                                \
    __VA_ARGS__                                                    \
  } value = INIT;                                                  \
  enum widget                                                      \
  {                                                                \
    combobox                                                       \
  };                                                               \
  operator enum_type&() noexcept { return value; }                 \
  operator const enum_type&() const noexcept { return value; }     \
  auto& operator=(enum_type t) noexcept                            \
  {                                                                \
    value = t;                                                     \
    return *this;                                                  \
  }

// ------------------------------------------------------------------ ossia
namespace ossia
{
template <typename T>
inline bool safe_isfinite(T v) noexcept
{
  return std::isfinite(v);
}
template <typename T>
inline bool safe_isnan(T v) noexcept
{
  return std::isnan(v);
}
template <typename... T>
using variant = std::variant<T...>;
using std::get;
using std::get_if;
}

// ------------------------------------------------------------------- rnd
namespace rnd
{
struct pcg
{
  using result_type = uint64_t;
  explicit pcg(std::random_device& d) : g{(uint64_t(d()) << 32) | d()} {}
  static constexpr result_type min() { return std::mt19937_64::min(); }
  static constexpr result_type max() { return std::mt19937_64::max(); }
  result_type operator()() { return g(); }
  std::mt19937_64 g;
};
}

// --------------------------------------------------------------- libremidi
namespace libremidi
{
enum class message_type : uint8_t
{
  NOTE_OFF = 0x80,
  NOTE_ON = 0x90,
};
struct message
{
  std::array<uint8_t, 3> bytes;
  int64_t timestamp{};
};
}

// -------------------------------------------------------------------- halp
namespace halp
{
template <std::size_t N>
struct static_string
{
  char value[N]{};
  constexpr static_string(const char (&s)[N])
  {
    for(std::size_t i = 0; i < N; i++)
      value[i] = s[i];
  }
};

struct range
{
  double min{0.}, max{1.}, init{0.};
};
struct xy_range
{
  double min{0.}, max{1.};
  struct
  {
    double x{}, y{};
  } init;
};
struct toggle_setup
{
  bool init{false};
};
template <typename T>
struct xy_t
{
  T x{}, y{};
};

template <typename Inner>
struct accurate_values
{
  // What came in a tick: (sample, value), in order
  struct entry
  {
    int at;
    float v;
  };
  std::vector<entry> list;
  std::size_t size() const noexcept { return list.size(); }
  bool empty() const noexcept { return list.empty(); }
  const entry* nth(std::size_t i) const noexcept { return &list[i]; }
  void clear() { list.clear(); }
};

template <static_string, auto R = range{}>
struct slider_base
{
  float value = float(R.init);
  static constexpr auto get_range() { return R; }
  operator float&() noexcept { return value; }
  operator const float&() const noexcept { return value; }
  auto& operator=(float v) noexcept
  {
    value = v;
    return *this;
  }
};
template <static_string L, auto R = range{}>
struct hslider_f32 : slider_base<L, R>
{
};
template <static_string L, auto R = range{}>
struct vslider_f32 : slider_base<L, R>
{
};
template <static_string L, auto R = range{}>
struct knob_f32 : slider_base<L, R>
{
};
template <static_string L, auto R = range{}, int = 0>
struct time_chooser : slider_base<L, R>
{
};

template <static_string, auto R = range{}>
struct spinbox_i32
{
  int value = int(R.init);
  static constexpr auto get_range() { return R; }
  operator int&() noexcept { return value; }
  operator const int&() const noexcept { return value; }
  auto& operator=(int v) noexcept
  {
    value = v;
    return *this;
  }
};

template <static_string, toggle_setup S = toggle_setup{}>
struct toggle
{
  bool value = S.init;
  operator bool&() noexcept { return value; }
  operator const bool&() const noexcept { return value; }
  auto& operator=(bool v) noexcept
  {
    value = v;
    return *this;
  }
};

template <static_string>
struct impulse_button
{
  bool value{false};
  operator bool&() noexcept { return value; }
  operator const bool&() const noexcept { return value; }
};

template <static_string, auto R = xy_range{}>
struct xy_pad_f32
{
  xy_t<float> value{float(R.init.x), float(R.init.y)};
  static constexpr auto get_range() { return R; }
};

// Marks a control whose values come with their sample in a tick
template <typename C>
struct accurate : C
{
  accurate_values<float> values;
};

struct pow_mapper_tag
{
};
template <int>
struct pow_mapper
{
};
template <typename>
struct inverse_mapper
{
};
template <typename>
struct log_mapper
{
};

// ---- grid
enum class grid_unit : int8_t
{
  parent = -1,
  free = 0,
  note = 1,
  bars = 2,
  period = 3,
};
enum class grid_units : int8_t
{
  musical
};
struct grid_value
{
  grid_unit unit{grid_unit::free};
  double value{};
  double offset{};
  constexpr bool none() const noexcept { return unit == grid_unit::free && !(value > 0.); }
  static constexpr grid_value seconds(double s) noexcept { return {grid_unit::free, s, 0.}; }
  static constexpr grid_value note(double f) noexcept { return {grid_unit::note, f, 0.}; }
  static constexpr grid_value bars(double c) noexcept { return {grid_unit::bars, c, 0.}; }
  constexpr bool operator==(const grid_value&) const noexcept = default;
};
struct grid_setup
{
  grid_units units{};
  grid_value init{};
  int max_bars{16};
  double max_seconds{8.};
};
template <static_string, grid_setup S = grid_setup{}>
struct grid_chooser
{
  grid_value value = S.init;
};

using quarter_note = double;
[[nodiscard]] constexpr int64_t musical_to_frame(
    double position, double start, double end, int64_t frames) noexcept
{
  const auto abs = [](double x) { return x < 0. ? -x : x; };
  const double duration = end - start;
  const double r = (position - start) / duration;
  const double tolerance = 16. * std::numeric_limits<double>::epsilon()
                           * std::max({abs(position), abs(start), abs(end)})
                           / abs(duration);
  const double v = (r + tolerance) * double(frames);
  const auto i = int64_t(v);
  return double(i) > v ? i - 1 : i;
}

struct tick_musical
{
  int frames{};
  double tempo = 120.;
  struct
  {
    int num{};
    int denom{};
  } signature;
  int64_t position_in_frames{};
  double position_in_nanoseconds{};
  quarter_note start_position_in_quarters{};
  quarter_note end_position_in_quarters{};
  quarter_note last_signature_change{};
  quarter_note bar_at_start{};
  quarter_note bar_at_end{};

  template <typename F>
  void for_each_bar_segment(double lo, double hi, F&& fn) const noexcept
  {
    const bool valid_sig = signature.num > 0 && signature.denom > 0;
    const double quarters_in_bar = valid_sig ? 4. * signature.num / signature.denom : 4.;
    if(!(quarters_in_bar > 0.))
      return;

    constexpr double eps = 1e-9;
    const bool rewinding = end_position_in_quarters < start_position_in_quarters;
    const double near_bar = rewinding ? bar_at_end : bar_at_start;
    const double far_bar = rewinding ? bar_at_start : bar_at_end;

    double b = near_bar;
    for(int i = 0; i < 1024 && b < far_bar - eps; i++)
    {
      const double next = (b + quarters_in_bar < far_bar) ? b + quarters_in_bar : far_bar;
      if(next > lo + eps && b < hi + eps)
        fn(b, next);
      b += quarters_in_bar;
    }

    b = (far_bar > near_bar) ? far_bar : near_bar;
    for(int i = 0; i < 1024 && b < hi + eps; i++)
    {
      fn(b, b + quarters_in_bar);
      b += quarters_in_bar;
    }
  }
};

struct setup
{
  double rate{};
  int frames{};
};

// ---- the grid's next point, from halp/grid.hpp
struct grid_period
{
  int64_t length{};
  int64_t position{};
};
namespace grid_detail
{
inline std::optional<int> next_frame_point(double step, double elapsed, int frames) noexcept
{
  if(!(step > 0.) || frames <= 0)
    return std::nullopt;
  constexpr double eps = 1e-9;
  const double k = std::ceil(elapsed / step - eps);
  const double rel = k * step - elapsed;
  if(rel >= double(frames))
    return std::nullopt;
  const double f = std::floor(rel + eps);
  return int(f < 0. ? 0. : f >= frames ? frames - 1 : f);
}
}
template <typename Tick>
std::optional<int> next_grid_point(
    const grid_value& g, const Tick& tk, double sample_rate,
    const grid_period& period = {}) noexcept
{
  if(g.none())
    return 0;
  if(!(g.value > 0.) || tk.frames <= 0)
    return std::nullopt;

  switch(g.unit)
  {
    case grid_unit::free: {
      if(!(sample_rate > 0.))
        return std::nullopt;
      const double elapsed
          = period.length > 0 ? double(period.position) : double(tk.position_in_frames);
      return grid_detail::next_frame_point(g.value * sample_rate, elapsed, tk.frames);
    }
    case grid_unit::period: {
      if(period.length <= 0)
        return std::nullopt;
      return grid_detail::next_frame_point(
          g.value * double(period.length), double(period.position), tk.frames);
    }
    case grid_unit::note:
    case grid_unit::bars: {
      const double lo = tk.start_position_in_quarters;
      const double hi = tk.end_position_in_quarters;
      if(!(hi > lo))
        return std::nullopt;

      const bool valid_sig = tk.signature.num > 0 && tk.signature.denom > 0;
      const double quarters_in_bar = valid_sig ? 4. * tk.signature.num / tk.signature.denom : 4.;
      const double unit = g.unit == grid_unit::note ? 4. * g.value : g.value * quarters_in_bar;
      if(!(unit > 0.))
        return std::nullopt;

      constexpr double eps = 1e-9;
      const auto frame_of = [&](double p) {
        const int64_t f = musical_to_frame(p, lo, hi, tk.frames);
        return int(f < 0 ? 0 : f >= tk.frames ? tk.frames - 1 : f);
      };

      if(g.unit == grid_unit::bars || unit >= quarters_in_bar - eps)
      {
        const double origin = tk.last_signature_change;
        const double k = std::ceil((lo - origin) / unit - eps);
        const double p = origin + k * unit;
        if(p >= hi)
          return std::nullopt;
        return frame_of(p);
      }

      double best = hi;
      tk.for_each_bar_segment(lo, hi, [&](double bar_line, double next_bar) {
        double k = std::ceil((lo - bar_line) / unit - eps);
        if(k < 0.)
          k = 0.;
        const double p = bar_line + k * unit;
        if(p < next_bar - eps && p < best)
          best = p;
      });
      if(best >= hi)
        return std::nullopt;
      return frame_of(best);
    }
    case grid_unit::parent:
      break;
  }
  return std::nullopt;
}

// ---- audio, midi, sounds
template <static_string, typename FP>
struct variable_audio_bus
{
  FP** samples{};
  int channels{};
  std::function<void(int)> request_channels;
  FP* operator[](int i) const noexcept { return samples[i]; }
};
template <static_string, typename T>
struct val_port
{
  T value{};
};

template <static_string, typename Msg>
struct midi_bus
{
  std::vector<Msg> midi_messages;
  auto begin() noexcept { return midi_messages.begin(); }
  auto end() noexcept { return midi_messages.end(); }
  auto begin() const noexcept { return midi_messages.begin(); }
  auto end() const noexcept { return midi_messages.end(); }
  bool empty() const noexcept { return midi_messages.empty(); }
  std::size_t size() const noexcept { return midi_messages.size(); }
};

template <typename T>
struct soundfile_view
{
  const T** data{};
  int64_t frames{};
  int32_t channels{};
  int32_t rate{};
  std::string_view filename;
};
template <static_string, typename T = float>
struct soundfile_port
{
  operator bool() const noexcept
  {
    return soundfile.data && soundfile.channels > 0 && soundfile.frames > 0;
  }
  int channels() const noexcept { return soundfile.channels; }
  int64_t frames() const noexcept { return soundfile.frames; }
  const T* operator[](int c) const noexcept { return soundfile.data[c]; }
  soundfile_view<T> soundfile;
};

[[nodiscard]] inline std::optional<int> folder_index(std::string_view value) noexcept
{
  // strtod, not from_chars: Apple's libc++ deletes the floating-point overload
  // below macOS 13.3
  if(value.empty())
    return std::nullopt;
  const std::string text{value};
  char* end = nullptr;
  errno = 0;
  const double d = std::strtod(text.c_str(), &end);
  if(errno != 0 || end != text.c_str() + text.size())
    return std::nullopt;
  if(d < 0. || d > 1e6)
    return std::nullopt;
  return int(d);
}
template <static_string, static_string, auto Ext = 0>
struct folder_combobox
{
  std::string value{};
  [[nodiscard]] std::optional<int> index() const noexcept { return folder_index(value); }
};

enum class sound_status : uint8_t
{
  unloaded,
  loading,
  ready,
  failed
};
struct sound_view
{
  std::string_view name;
  const float* const* data{};
  int64_t frames{};
  int32_t channels{};
  int32_t rate{};
  sound_status status{};
  std::atomic<int32_t>* pins{};
  std::atomic<bool>* requested{};
};
class sound_pin
{
public:
  sound_pin() noexcept = default;
  explicit sound_pin(const sound_view& s) noexcept : m_pins{s.pins}
  {
    if(m_pins)
      m_pins->fetch_add(1, std::memory_order_relaxed);
  }
  sound_pin(sound_pin&& o) noexcept : m_pins{std::exchange(o.m_pins, nullptr)} { }
  sound_pin& operator=(sound_pin&& o) noexcept
  {
    if(this != &o)
    {
      reset();
      m_pins = std::exchange(o.m_pins, nullptr);
    }
    return *this;
  }
  sound_pin(const sound_pin&) = delete;
  sound_pin& operator=(const sound_pin&) = delete;
  ~sound_pin() { reset(); }
  void reset() noexcept
  {
    if(m_pins)
    {
      m_pins->fetch_sub(1, std::memory_order_release);
      m_pins = nullptr;
    }
  }
  explicit operator bool() const noexcept { return m_pins; }

private:
  std::atomic<int32_t>* m_pins{};
};
struct sound_set_view
{
  std::span<const sound_view> sounds;
  std::string_view folder;
  uint64_t generation{};
};
template <static_string>
struct sound_set
{
  std::string value; // the folder
  [[nodiscard]] std::size_t size() const noexcept { return files.sounds.size(); }
  [[nodiscard]] bool empty() const noexcept { return files.sounds.empty(); }
  const sound_view& operator[](std::size_t i) const noexcept { return files.sounds[i]; }
  [[nodiscard]] uint64_t generation() const noexcept { return files.generation; }
  [[nodiscard]] int find(std::string_view name) const noexcept
  {
    for(std::size_t i = 0; i < files.sounds.size(); i++)
      if(files.sounds[i].name == name)
        return int(i);
    return -1;
  }
  void request(std::size_t) const noexcept { }
  [[nodiscard]] sound_pin pin(std::size_t i) const noexcept { return sound_pin{files.sounds[i]}; }
  sound_set_view files;
};
}

// avnd: what the processor asks of its controls' ranges
namespace avnd
{
template <typename F>
concept has_range = requires { F::get_range(); };
template <typename F>
constexpr auto get_range()
{
  return F::get_range();
}
}
