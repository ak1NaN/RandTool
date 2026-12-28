#pragma once
// The 1.7 panel in macOS/Panel.hpp is platform-neutral C++.
// Build the same state machine on both systems. Keep only the OS bindings here.
#include "../../macOS/Panel.hpp"
#include <cwchar>
#include <memory>
namespace sml {
using Runtime=run::Processor;
using RunState=run::RunState;
namespace win {
using Logic=mac::Panel;
using mac::Button,mac::MapButton,mac::RunButton,mac::HzButton,mac::SyncButton,mac::FastButton;
using mac::HoldButton,mac::Retrigger,mac::Reseed,mac::PowerButton,mac::buttonCount,mac::buttons;
using mac::tracing,mac::hit,mac::Menu,mac::paintInterval,mac::seedTitle,mac::seedArrow,mac::seedEntry;
using mac::repeatBox,mac::phaseChoice,mac::phases,mac::modeBox,mac::manualSeed,mac::repeatButton;
}
}
