#include "chime.h"

#include "system/installer-ui/sound.h"

namespace dfb {

namespace sound = dainstall::sound;

void play_cue(const std::string &name) {
  try {
    const std::string cue = name == "welcome" ? "greeting" : name;
    sound::Env env = sound::current_env();
    sound::Client client(env);
    // ensure() starts the player when sound is allowed here and there is a device; it queues the datagram behind its start.
    if (client.wants(cue) && sound::ensure(env, 60.0)) client.play(cue);
  } catch (...) {}
}

void set_sound(const std::string &mode) {
  try {
    sound::ctl("mode=" + mode);
  } catch (...) {}
}

}  // namespace dfb
