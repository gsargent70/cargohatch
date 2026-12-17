#pragma once

#include <QString>

#include <functional>

// LOOK-05: a short sound when a long job is done, and when one has a
// problem. CargoHatch's own sounds (tools/make-sounds.py makes them), played
// through the desktop's sound server.
namespace Sounds {

enum class Event { Done, Problem };

// The sound's file, in the program's resources.
QString file(Event event);
// Loads the sounds, so the first plays at once.
void prepare();
void play(Event event);

// For tests and test copies of the program: where sounds go instead of the
// speakers.
using Player = std::function<void(Event event)>;
void setPlayer(Player player);

} // namespace Sounds
