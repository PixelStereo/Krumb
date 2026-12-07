#pragma once
// A compact panel: the sound and its region, the controls played most, and
// every other one behind "All settings".
#include "PluginProcessor.hpp"

#include <functional>
#include <memory>
#include <vector>

namespace krumbplug
{
class Look final : public juce::LookAndFeel_V4
{
public:
  Look();
};

//! The sound, the part of it that plays, Position and the grains
class Waveform final : public juce::Component
{
public:
  explicit Waveform(Processor& p) : m_processor(p) { }
  void paint(juce::Graphics& g) override;
  void mouseDown(const juce::MouseEvent& e) override;
  void mouseDrag(const juce::MouseEvent& e) override;
  void mouseUp(const juce::MouseEvent& e) override;

private:
  enum class Drag { None, Start, End, Position };
  float value(app::P id) const;
  void set(app::P id, float v);
  juce::RangedAudioParameter& parameter(app::P id) const;
  float place(const juce::MouseEvent& e) const;

  Processor& m_processor;
  Drag m_drag{Drag::None};
  std::shared_ptr<app::Sound> m_sound;
  std::vector<juce::Range<float>> m_peaks;
};

//! One control of the app: a knob, a list or a switch, with its name
class Control final : public juce::Component
{
public:
  Control(Processor& p, app::P id);
  void resized() override;
  const int span; // the columns it takes in its section

private:
  juce::Label m_name;
  std::unique_ptr<juce::Slider> m_knob;
  std::unique_ptr<juce::ComboBox> m_list;
  std::unique_ptr<juce::ToggleButton> m_switch;
  std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> m_knobLink;
  std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> m_listLink;
  std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> m_switchLink;
};

class Editor final
    : public juce::AudioProcessorEditor
    , public juce::FileDragAndDropTarget
    , private juce::ChangeListener
    , private juce::Timer
{
public:
  explicit Editor(Processor& p);
  ~Editor() override;

  void paint(juce::Graphics& g) override;
  void resized() override;
  bool isInterestedInFileDrag(const juce::StringArray& files) override { return files.size() > 0; }
  void filesDropped(const juce::StringArray& files, int, int) override;

private:
  struct Section
  {
    juce::String name;
    std::vector<std::unique_ptr<Control>> controls;
    juce::Rectangle<int> bounds;
  };

  void changeListenerCallback(juce::ChangeBroadcaster*) override { refresh(); }
  void timerCallback() override;
  void refresh();
  void showStatus();
  void choose(bool folder);

  Processor& m_processor;
  Look m_look;
  juce::TextButton m_openFile{"Open file..."}, m_openFolder{"Open folder..."};
  juce::TextButton m_trigger{"Trigger"}, m_all{"All settings"};
  juce::ComboBox m_source, m_sounds;
  juce::Label m_status;
  Waveform m_wave;
  std::vector<Section> m_sections;
  juce::GenericAudioProcessorEditor m_generic;
  juce::Viewport m_viewport;
  std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> m_sourceLink;
  std::unique_ptr<juce::FileChooser> m_chooser;
  juce::TooltipWindow m_tooltips{this};
};
}
