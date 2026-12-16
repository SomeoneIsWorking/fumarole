#pragma once

// One Wine session spans one X display (docs/issues/one-display-per-prefix.md): its desktop and
// explorer live on the display of the process that brought the session up.
namespace fumarole::launcher {

// Records this process's DISPLAY as the session's when it is the first to ask, in a volatile key
// that lives as long as the session. False, reported, when the session already runs on another
// display: a game there would lose its windows, and its launch would die with the session's owner.
// Called before anything asks for the desktop.
bool join_session_display();

} // namespace fumarole::launcher
