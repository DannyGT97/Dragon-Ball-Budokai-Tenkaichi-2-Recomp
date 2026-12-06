// The typeface of the port's own menus (the settings screen, the launcher), set by the setting "Menu font". The game's own text
// (its pause menu) is a bitmap font inside the game and does not use this.
#pragma once
#include <string>
inline std::string& uiFontFace() {static std::string face="Segoe UI";return face;}
// "" is the default face.
inline void setUiFont(const std::string& face) {uiFontFace()=face.empty()?std::string("Segoe UI"):face;}
