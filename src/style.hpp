#pragma once
#include <pxs/Theme.h>

namespace app
{
//! pxs-qt's graphite for every surface and every text; only the accents come from the logo: the cyan of the grains going in
//! (focus, dials, what goes in), the orange of the ones coming out (what is on, what goes out), its yellow and red for a
//! warning and a clip.
inline pxs::Palette palette()
{
  pxs::Palette p = pxs::graphite();
  p.link = "#22D3EE";
  p.fill = "#F97316";
  p.in = "#22D3EE";
  p.out = "#F97316";
  p.ok = "#22D3EE";
  p.warn = "#FBBF24";
  p.bad = "#DC2626";
  return p;
}

//! Only tokens: the colours are the palette's
inline QString styleSheet()
{
  return QStringLiteral(R"(
QMenuBar { background:@window; color:@muted; }
QMenuBar::item { padding:3px 9px; background:transparent; border-radius:4px; }
QMenuBar::item:selected { background:@midlight; color:@text; }
QMenu { background:@base; color:@text; border:1px solid @light; padding:3px; }
QMenu::item { padding:4px 20px; border-radius:4px; }
QMenu::item:selected { background:@midlight; }
QMenu::separator { height:1px; background:@light; margin:3px 6px; }
QStatusBar { background:@dark; color:@muted; border-top:1px solid @light; }
QStatusBar::item { border:none; }
QStatusBar QLabel { padding:1px 6px; }
QLabel#caption { color:@muted; font-size:10px; }
QLabel#stat { color:@muted; font-size:10px; letter-spacing:1px; }

QFrame#topbar { background:@base; border:1px solid @light; border-radius:10px; }
QFrame#footer { background:@base; border:1px solid @light; border-radius:10px; }
QFrame#sep { background:@light; max-width:1px; min-width:1px; }

QPushButton { background:@button; color:@text; border:1px solid @light; border-radius:6px; padding:3px 10px; min-height:18px; }
QPushButton:hover { border-color:@focus; }
QPushButton:pressed { background:@midlight; }
QPushButton:disabled { color:@placeholder; }
QPushButton:checked { border-color:@focus; color:@focus; }
QPushButton#toggle { padding:3px 8px; }
QPushButton#toggle:checked { background:@fill; color:@dark; border-color:@fill; font-weight:600; }
QPushButton#learn:checked { background:@bad; color:@text; border-color:@bad; }
QPushButton#trigger { background:transparent; color:@fill; border:1.5px solid @fill; border-radius:8px; font-weight:600; letter-spacing:1px; }
QPushButton#trigger:hover { background:@midlight; }
QPushButton#trigger:pressed { background:@fill; color:@dark; }
QToolButton { background:@button; color:@text; border:1px solid @light; border-radius:6px; padding:3px 10px; }
QToolButton:hover { border-color:@focus; }
QToolButton::menu-indicator { image:none; width:0; }

QComboBox { background:@dark; color:@text; border:1px solid @light; border-radius:6px; padding:2px 8px; min-height:18px; }
QComboBox:hover, QComboBox:focus { border-color:@focus; }
QComboBox:disabled { color:@placeholder; }
QComboBox QAbstractItemView { background:@base; color:@text; border:1px solid @light; selection-background-color:@midlight; outline:none; }
QComboBox::drop-down { border:none; width:18px; }

QGroupBox#section { background:@base; border:1px solid @light; border-radius:10px; margin-top:9px; padding-top:4px; }
QGroupBox#section::title { color:@text; subcontrol-origin:margin; left:7px; padding:0 4px; font-weight:700; letter-spacing:2px; }

QListWidget { background:@dark; color:@text; border:1px solid @light; border-radius:6px; outline:none; }
QListWidget::item { padding:3px 4px; }
QListWidget::item:selected { background:@midlight; color:@text; }
QWidget#drawer { background:@window; border:1px solid @light; }
QDoubleSpinBox#spreadValue { font-size:10px; }
QDoubleSpinBox#spreadValue:enabled { color:@muted; }
QDoubleSpinBox#windowValue { background:@dark; color:@text; border:1px solid @light; border-radius:6px; padding:0 6px; }
QDoubleSpinBox#windowValue:hover, QDoubleSpinBox#windowValue:focus { border-color:@focus; }
QDoubleSpinBox#windowValue:disabled { color:@placeholder; }
QLineEdit#numedit { background:@dark; color:@text; border:none; border-radius:6px; font-weight:600; }
)");
}
}
