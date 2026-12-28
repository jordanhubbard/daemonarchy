// The one call slices B (configurator, first boot) and D (sound) share. B calls it at the moments that deserve a cue (the install is confirmed,
// a step failed, the first boot's welcome); D decides what it plays, on which device and at which volume (system/installer-ui/sound*).
#pragma once
#include <string>

namespace dfb {

// Play the cue called `name` ("boot", "commit", "error", "welcome"). Never throws, never blocks for long, never fails the caller: with no sound
// device, a muted or quiet setting, or an unknown name it does nothing.
void play_cue(const std::string &name);

}  // namespace dfb
