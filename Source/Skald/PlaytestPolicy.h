#pragma once
namespace SkaldPlaytest {
constexpr bool AutoEnable(bool editor,bool commandlet,bool game,bool unattended,bool explicitMode,bool preference) {
    return editor && !commandlet && !game && !unattended && !explicitMode && preference;
}
constexpr bool DevelopmentDefault(bool developmentGame,bool commandlet,bool server,bool explicitMode) {
    return developmentGame && !commandlet && !server && !explicitMode;
}
bool EditorDefault();
bool FullTabletop();
}
