#pragma once

#include <QString>

namespace AutoStart {

bool isSupported();
bool isEnabled();
bool setEnabled(bool enabled, QString *errorMessage = nullptr);

// Keeps an existing startup entry pointed at the current executable path.
// Does nothing when auto-start has never been enabled.
void refresh();

} // namespace AutoStart
