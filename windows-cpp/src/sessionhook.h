#pragma once

// Makes the bash shells Star Term starts (WSL and local) blank the window,
// keeping scrollback, when a command opens a new interactive session.
// Call once at startup, before any terminal session exists.
void installSessionHook();
