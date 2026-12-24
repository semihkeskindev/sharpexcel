// Stopping long operations from outside.
#pragma once

namespace sharpexcel {

/// Called at regular intervals while reading, writing and calculating. If it throws, the operation stops and
/// the exception leaves the call that started it. Use it for time limits or a cancel button. Each thread has
/// its own handler; nullptr turns it off.
using InterruptHandler = void (*)();
void setInterruptHandler(InterruptHandler handler) noexcept;

}  // namespace sharpexcel
