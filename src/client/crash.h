// What a pilot can send when something went wrong. log.txt next to the settings says what the game did, log-before.txt is the
// run before, and when the game stops by accident crash.txt says what it was doing and where in the program. Nothing is sent
// by itself, and no token, server address or folder name goes in.
#pragma once
#include <string>
namespace fpv {
void crashWatch(const std::string& file);  // call once at the start
void crashDoing(const std::string& what);  // for the note, cheap
void crashNote(const std::string& why);    // writes it without a crash, for errors that end the game
bool crashedBefore();                      // the last run ended with such a note
void logLine(const std::string& what);     // with the time since the start; a few a minute, not every picture
void logHide(const std::string& secret);   // never appears in the log from now on
void crashBeat();                          // for every picture: a watcher notes where the game hangs when these stop
void logEnd();                             // the game was closed as it should be
int memoryMB();                            // of this program
std::string makeReport();                  // all of it in one file, returns its path, or "" when that failed
}  // namespace fpv
