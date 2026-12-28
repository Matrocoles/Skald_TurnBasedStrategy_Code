#pragma once
namespace SkaldPlaytest {
constexpr bool AutoEnable(bool editor,bool commandlet,bool game,bool unattended,bool explicitMode,bool preference) {
    return editor && !commandlet && !game && !unattended && !explicitMode && preference;
}
bool EditorDefault();
}
