#include "PluginEditor.hpp"

#include "Sounds.hpp"

#include <algorithm>
#include <cmath>

namespace krumbplug
{
namespace
{
// The graphite of the app, with the accents of its logo: cyan in, orange out
const juce::Colour window{0xff1a1c20}, panel{0xff23262c}, edge{0xff353a43}, text{0xffe4e7ec}, muted{0xff8d96a5};
const juce::Colour cyan{0xff22d3ee}, orange{0xfff97316};
}

Look::Look()
{
  setColour(juce::ResizableWindow::backgroundColourId, window);
  setColour(juce::Label::textColourId, text);
  setColour(juce::Slider::rotarySliderFillColourId, cyan);
  setColour(juce::Slider::rotarySliderOutlineColourId, edge);
  setColour(juce::Slider::thumbColourId, cyan);
  setColour(juce::Slider::trackColourId, cyan.darker());
  setColour(juce::Slider::textBoxTextColourId, text);
  setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
  setColour(juce::TextButton::buttonColourId, panel);
  setColour(juce::TextButton::buttonOnColourId, orange);
  setColour(juce::TextButton::textColourOffId, text);
  setColour(juce::TextButton::textColourOnId, window);
  setColour(juce::ComboBox::backgroundColourId, panel);
  setColour(juce::ComboBox::outlineColourId, edge);
  setColour(juce::ComboBox::textColourId, text);
  setColour(juce::PopupMenu::backgroundColourId, panel);
  setColour(juce::PopupMenu::textColourId, text);
  setColour(juce::PopupMenu::highlightedBackgroundColourId, edge);
  setColour(juce::ToggleButton::tickColourId, orange);
  setColour(juce::ToggleButton::textColourId, text);
}

// ---- the waveform

juce::RangedAudioParameter& Waveform::parameter(app::P id) const
{
  return *m_processor.parameters().getParameter(app::defs[id].address);
}

float Waveform::value(app::P id) const
{
  return m_processor.parameters().getRawParameterValue(app::defs[id].address)->load();
}

void Waveform::set(app::P id, float v)
{
  auto& p = parameter(id);
  p.setValueNotifyingHost(p.convertTo0to1(v));
}

float Waveform::place(const juce::MouseEvent& e) const
{
  return juce::jlimit(0.f, 1.f, e.position.x / float(std::max(1, getWidth())));
}

void Waveform::mouseDown(const juce::MouseEvent& e)
{
  const float w = float(getWidth());
  const float start = value(app::SampleStart) * w, end = value(app::SampleEnd) * w;
  m_drag = std::abs(e.position.x - start) < 7.f ? Drag::Start
           : std::abs(e.position.x - end) < 7.f ? Drag::End
                                                : Drag::Position;
  const auto id = m_drag == Drag::Start ? app::SampleStart : m_drag == Drag::End ? app::SampleEnd : app::Position;
  parameter(id).beginChangeGesture();
  mouseDrag(e);
}

void Waveform::mouseDrag(const juce::MouseEvent& e)
{
  const float at = place(e);
  if(m_drag == Drag::Start)
    set(app::SampleStart, std::min(at, value(app::SampleEnd)));
  else if(m_drag == Drag::End)
    set(app::SampleEnd, std::max(at, value(app::SampleStart)));
  else if(m_drag == Drag::Position)
  {
    // Position is a part of the region
    const float start = value(app::SampleStart), length = value(app::SampleEnd) - start;
    set(app::Position, length > 0.f ? juce::jlimit(0.f, 1.f, (at - start) / length) : 0.f);
  }
  repaint();
}

void Waveform::mouseUp(const juce::MouseEvent&)
{
  if(m_drag == Drag::None)
    return;
  const auto id = m_drag == Drag::Start ? app::SampleStart : m_drag == Drag::End ? app::SampleEnd : app::Position;
  parameter(id).endChangeGesture();
  m_drag = Drag::None;
}

void Waveform::paint(juce::Graphics& g)
{
  const auto area = getLocalBounds().toFloat();
  g.setColour(panel);
  g.fillRoundedRectangle(area, 8.f);

  const auto sound = m_processor.shownSound();
  const int width = getWidth();
  if(sound != m_sound || int(m_peaks.size()) != width)
  {
    m_sound = sound;
    m_peaks.assign(std::size_t(std::max(width, 0)), {});
    if(sound && sound->frames() > 0)
    {
      const auto frames = sound->frames();
      for(std::size_t x = 0; x < m_peaks.size(); x++)
      {
        const auto from = x * frames / m_peaks.size();
        const auto to = std::min(frames, std::max(from + 1, (x + 1) * frames / m_peaks.size()));
        float lo = 0.f, hi = 0.f;
        for(const auto& channel : sound->data)
          for(auto i = from; i < to; i++)
          {
            lo = std::min(lo, channel[i]);
            hi = std::max(hi, channel[i]);
          }
        m_peaks[x] = {lo, hi};
      }
    }
  }
  if(!sound)
  {
    g.setColour(muted);
    g.drawText("Drop a sound or a folder here", getLocalBounds(), juce::Justification::centred);
    return;
  }

  const float mid = area.getCentreY(), half = area.getHeight() * 0.45f;
  const float start = value(app::SampleStart), end = value(app::SampleEnd);
  for(int x = 0; x < width; x++)
  {
    const float at = float(x) / float(width);
    g.setColour(at >= start && at <= end ? cyan.withAlpha(0.8f) : muted.withAlpha(0.35f));
    const auto peak = m_peaks[std::size_t(x)];
    g.drawVerticalLine(x, mid - juce::jlimit(-1.f, 1.f, peak.getEnd()) * half,
                       mid - juce::jlimit(-1.f, 1.f, peak.getStart()) * half + 1.f);
  }

  g.setColour(text);
  for(const float edgeAt : {start, end})
    g.fillRect(juce::jlimit(0.f, area.getWidth() - 2.f, edgeAt * area.getWidth() - 1.f), 0.f, 2.f, area.getHeight());

  g.setColour(orange);
  const float position = (start + value(app::Position) * (end - start)) * area.getWidth();
  g.fillRect(juce::jlimit(0.f, area.getWidth() - 2.f, position - 1.f), 0.f, 2.f, area.getHeight());

  auto& host = m_processor.host();
  for(int i = 0; i < host.headCount(); i++)
  {
    g.setColour(orange.withAlpha(juce::jlimit(0.15f, 1.f, float(host.headAmp(i)))));
    g.fillEllipse(float(host.headPos(i)) * area.getWidth() - 3.f, area.getBottom() - 12.f - float(i % 6) * 5.f, 6.f, 6.f);
  }
}

// ---- a control

Control::Control(Processor& p, app::P id)
    : span(id == app::OnMidi ? 2 : 1) // its choices are sentences
{
  const auto& d = app::defs[id];
  auto& state = p.parameters();
  m_name.setText(juce::CharPointer_UTF8(d.label), juce::dontSendNotification);
  m_name.setJustificationType(juce::Justification::centred);
  m_name.setFont(juce::FontOptions(11.f));
  m_name.setColour(juce::Label::textColourId, muted);
  m_name.setMinimumHorizontalScale(0.7f);
  addAndMakeVisible(m_name);
  const juce::String help = juce::CharPointer_UTF8(d.help);

  if(d.kind == app::Kind::Choice)
  {
    m_list = std::make_unique<juce::ComboBox>();
    if(auto* choice = dynamic_cast<juce::AudioParameterChoice*>(state.getParameter(d.address)))
      m_list->addItemList(choice->choices, 1);
    m_list->setTooltip(help);
    addAndMakeVisible(*m_list);
    m_listLink = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state, d.address, *m_list);
  }
  else if(d.kind == app::Kind::Bool)
  {
    m_switch = std::make_unique<juce::ToggleButton>();
    m_switch->setTooltip(help);
    addAndMakeVisible(*m_switch);
    m_switchLink = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state, d.address, *m_switch);
  }
  else
  {
    m_knob = std::make_unique<juce::Slider>(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
    m_knob->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 16);
    m_knob->setTooltip(help);
    addAndMakeVisible(*m_knob);
    m_knobLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state, d.address, *m_knob);
  }
}

void Control::resized()
{
  auto area = getLocalBounds();
  m_name.setBounds(area.removeFromTop(15));
  if(m_knob)
    m_knob->setBounds(area);
  if(m_list)
    m_list->setBounds(area.withSizeKeepingCentre(area.getWidth() - 4, 24));
  if(m_switch)
    m_switch->setBounds(area.withSizeKeepingCentre(28, 24));
}

// ---- the editor

Editor::Editor(Processor& p)
    : juce::AudioProcessorEditor(p)
    , m_processor(p)
    , m_wave(p)
    , m_generic(p)
{
  setLookAndFeel(&m_look);

  for(auto* c : std::initializer_list<juce::Component*>{
          &m_openFile, &m_openFolder, &m_source, &m_sounds, &m_status, &m_trigger, &m_all, &m_wave})
    addAndMakeVisible(c);
  m_openFile.onClick = [this] { choose(false); };
  m_openFolder.onClick = [this] { choose(true); };
  m_trigger.onClick = [this] { m_processor.host().trigger(); };
  m_all.setClickingTogglesState(true);
  m_all.onClick = [this] { resized(); };

  if(auto* choice = dynamic_cast<juce::AudioParameterChoice*>(p.parameters().getParameter(app::defs[app::Source].address)))
    m_source.addItemList(choice->choices, 1);
  m_sourceLink = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
      p.parameters(), app::defs[app::Source].address, m_source);
  m_sounds.setTextWhenNothingSelected("Sound in folder");
  m_sounds.onChange = [this] {
    auto& index = *m_processor.parameters().getParameter(app::defs[app::FolderIndex].address);
    index.beginChangeGesture();
    index.setValueNotifyingHost(index.convertTo0to1(float(m_sounds.getSelectedItemIndex())));
    index.endChangeGesture();
  };
  m_status.setColour(juce::Label::textColourId, muted);

  const std::pair<const char*, std::vector<app::P>> sections[] = {
      {"PLAY", {app::Continuous, app::Density, app::DensityDev, app::Quantize, app::OnMidi}},
      {"GRAIN", {app::Position, app::PositionDev, app::Scan, app::Duration, app::DurationDev}},
      {"PITCH", {app::Rate, app::RateDev, app::Reverse}},
      {"OUTPUT", {app::Gain, app::GainDev, app::Spread}},
      {"WINDOW", {app::WinMode, app::WinX, app::WinY}},
  };
  for(const auto& [name, ids] : sections)
  {
    auto& section = m_sections.emplace_back();
    section.name = name;
    for(const auto id : ids)
    {
      section.controls.push_back(std::make_unique<Control>(p, id));
      addAndMakeVisible(*section.controls.back());
    }
  }

  m_viewport.setViewedComponent(&m_generic, false);
  m_viewport.setScrollBarsShown(true, false);
  addChildComponent(m_viewport);

  m_processor.addChangeListener(this);
  setSize(860, 580);
  refresh();
  startTimerHz(30);
}

Editor::~Editor()
{
  m_processor.removeChangeListener(this);
  setLookAndFeel(nullptr);
}

void Editor::paint(juce::Graphics& g)
{
  g.fillAll(window);
  if(m_all.getToggleState())
    return;
  g.setFont(juce::FontOptions(11.f, juce::Font::bold));
  for(const auto& section : m_sections)
  {
    g.setColour(panel);
    g.fillRoundedRectangle(section.bounds.toFloat(), 8.f);
    g.setColour(text);
    g.drawText(section.name, section.bounds.withHeight(20).reduced(10, 0), juce::Justification::centredLeft);
  }
}

void Editor::resized()
{
  auto area = getLocalBounds().reduced(10);
  auto top = area.removeFromTop(28);
  m_openFile.setBounds(top.removeFromLeft(100));
  top.removeFromLeft(6);
  m_openFolder.setBounds(top.removeFromLeft(110));
  top.removeFromLeft(6);
  m_source.setBounds(top.removeFromLeft(110));
  top.removeFromLeft(6);
  m_sounds.setBounds(top.removeFromLeft(170));
  m_all.setBounds(top.removeFromRight(100));
  top.removeFromRight(6);
  m_trigger.setBounds(top.removeFromRight(80));
  top.removeFromRight(6);
  m_status.setBounds(top);

  area.removeFromTop(8);
  m_wave.setBounds(area.removeFromTop(150));
  area.removeFromTop(8);

  const bool all = m_all.getToggleState();
  m_viewport.setVisible(all);
  m_viewport.setBounds(area);
  m_generic.setSize(area.getWidth() - m_viewport.getScrollBarThickness(), m_generic.getHeight());
  for(auto& section : m_sections)
    for(auto& control : section.controls)
      control->setVisible(!all);

  // Two rows of sections: Play and Grain above, the three others below
  const int rowHeight = (area.getHeight() - 8) / 2;
  const auto columns = [](const Section& section) {
    int n = 0;
    for(const auto& control : section.controls)
      n += control->span;
    return n;
  };
  const auto layRow = [this, columns](juce::Rectangle<int> row, std::size_t from, std::size_t to) {
    int controls = 0;
    for(auto i = from; i < to; i++)
      controls += columns(m_sections[i]);
    const int gaps = 8 * int(to - from - 1);
    const int each = (row.getWidth() - gaps) / controls;
    for(auto i = from; i < to; i++)
    {
      auto& section = m_sections[i];
      section.bounds = i + 1 == to ? row : row.removeFromLeft(each * columns(section));
      row.removeFromLeft(8);
      auto inside = section.bounds.withTrimmedTop(22).withTrimmedBottom(6).reduced(4, 0);
      const int column = inside.getWidth() / columns(section);
      for(auto& control : section.controls)
      {
        const int width = column * control->span;
        control->setBounds(inside.removeFromLeft(width).withSizeKeepingCentre(width, std::min(inside.getHeight(), 100)));
      }
    }
  };
  auto first = area.removeFromTop(rowHeight);
  area.removeFromTop(8);
  layRow(first, 0, 2);
  layRow(area, 2, m_sections.size());
  repaint();
}

void Editor::refresh()
{
  const auto names = m_processor.folderNames();
  m_sounds.clear(juce::dontSendNotification);
  m_sounds.addItemList(names, 1);
  m_sounds.setEnabled(!names.isEmpty());
  showStatus();
}

void Editor::showStatus()
{
  const auto value = [this](app::P id) {
    return int(m_processor.parameters().getRawParameterValue(app::defs[id].address)->load());
  };
  const bool folder = value(app::Source) == app::FolderSource;
  m_sounds.setVisible(folder);
  // The list follows automation of the parameter
  if(folder && !m_sounds.isPopupActive() && m_sounds.getNumItems() > 0)
    m_sounds.setSelectedItemIndex(juce::jlimit(0, m_sounds.getNumItems() - 1, value(app::FolderIndex)),
                                  juce::dontSendNotification);
  m_status.setText(m_processor.status(), juce::dontSendNotification);
  m_wave.repaint();
}

void Editor::timerCallback()
{
  showStatus();
}

void Editor::choose(bool folder)
{
  m_chooser = std::make_unique<juce::FileChooser>(
      folder ? "Open a folder of sounds" : "Open a sound", juce::File(),
      folder ? juce::String() : juce::String("*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a;*.caf"));
  const auto flags = juce::FileBrowserComponent::openMode
                     | (folder ? juce::FileBrowserComponent::canSelectDirectories
                               : juce::FileBrowserComponent::canSelectFiles);
  m_chooser->launchAsync(flags, [this](const juce::FileChooser& chooser) {
    if(const auto result = chooser.getResult(); result.exists())
      m_processor.open(result);
  });
}

void Editor::filesDropped(const juce::StringArray& files, int, int)
{
  const juce::File first{files[0]};
  if(first.isDirectory() || isSound(first))
    m_processor.open(first);
}
}
