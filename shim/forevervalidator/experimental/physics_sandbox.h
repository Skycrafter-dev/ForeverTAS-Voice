// Voice module shim: only the input event types the input-script parser uses.
#pragma once
#include <cstdint>
#include "forevervalidator/input_state.h"
namespace forevervalidator::experimental {
enum class PhysicsSandboxInputAction : std::uint8_t {
    Unmapped, Accelerate, Gas, Brake, Steer, SteerLeft, SteerRight, RaceRunning, FinishLine, Respawn,
};
enum class PhysicsSandboxInputValueKind : std::uint8_t { None, Switch, Analog };
enum class PhysicsSandboxSwitchState : std::uint8_t { Released, Pressed, NonCanonicalActive };
struct PhysicsSandboxInputValue {
    PhysicsSandboxInputValueKind kind = PhysicsSandboxInputValueKind::None;
    PhysicsSandboxSwitchState switchState = PhysicsSandboxSwitchState::Released;
    AnalogInputState analog = 0;
};
struct PhysicsSandboxInputEvent {
    std::int32_t timeMs = 0;
    PhysicsSandboxInputAction action = PhysicsSandboxInputAction::Unmapped;
    PhysicsSandboxInputValue value{};
};
}  // namespace forevervalidator::experimental
