// Autosave (the setting "Quick saving", BT2_QUICK_SAVING=1; DX fork): when the game opens its question "Save game data?"
// (a message box, the same one quick start answers: probe/quick_start.cpp), the port answers Yes with the presses a player
// would make, shows a small saving icon at the bottom right and keeps the game's pictures covered and in fast forward until
// the game is done, so the question and the card messages that follow do not interrupt play. Nothing of the game's own save
// code changes: the game still asks, and writes the card as it always does.
//
// The question is recognised by its text: the box's structure points to the question's UTF-16 string (directly or through
// one more pointer). Every box the game opens is logged to the run's messages ("Autosave: ...") with the texts found, so a
// question that is not recognised can be told from the log. A press by the player, an unknown question while saving, or a
// limit of time ends it at once and hands the game back.
#pragma once
#include <functional>
#include <string>
class EeRuntime;
namespace autosave {
struct Hooks {
    std::function<void(bool)> fast;   // Fast forward on or off; may be empty.
    std::function<void(bool)> cover;  // The game's pictures covered or shown; may be empty.
    std::function<void(bool)> badge;  // The saving icon shown or hidden; may be empty.
    std::function<void(const std::string&)> shot; // Writes the game's last picture as a PPM file (BT2_SHOT, tool runs); may be empty.
};
// `answer`: the setting is on (the question is answered); off, the boxes the game opens are only logged (the debug log).
void install(EeRuntime& runtime,Hooks hooks,bool answer);
// One line: how many saves were answered, for the run's messages.
std::string summary();
}
