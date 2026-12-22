import unreal

paths = [
    "/Game/C++_BPs/Skald_GM",
    "/Game/C++_BPs/Skald_GS",
    "/Game/C++_BPs/Skald_PC",
    "/Game/C++_BPs/Skald_PController",
    "/Game/C++_BPs/Skald_TM",
    "/Game/C++_BPs/Skald_PlayerState",
    "/Game/C++_BPs/Skald_AiController",
    "/Game/C++_BPs/Skald_MainHUDBP",
    "/Game/C++_BPs/Skald_Lobbymenu",
    "/Game/Blueprints/UI/Skald_StartGameWidget",
    "/Game/Blueprints/UI/Skald_DeployWidget",
    "/Game/Blueprints/UI/Skald_BattleHudWidget_SmallerUI",
    "/Game/C++_BPs/Skald_BatlleGameMode_SC",
    "/Game/Blueprints/UI/Skald_PrepareForBattleWidget",
    "/Game/Blueprints/UI/Skald_FighterSelectionWidget",
    "/Game/Blueprints/UI/Skald_FighterEntryWidget",
    "/Game/Blueprints/UI/Skald_BattleResultWidget",
    "/Game/Blueprints/UI/Skald_SaveGameWidget",
    "/Game/Blueprints/UI/Skald_LoadGameWidget",
]
if not hasattr(unreal, "BlueprintEditorLibrary") or not hasattr(unreal.BlueprintEditorLibrary, "compile_blueprint"):
    raise RuntimeError("Blueprint compile API unavailable")
for path in paths:
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError("Missing Blueprint " + path)
    unreal.BlueprintEditorLibrary.compile_blueprint(asset)
    generated = asset.generated_class()
    if generated is None:
        raise RuntimeError("No generated class after compilation: " + path)
    try:
        status = str(asset.get_editor_property("status"))
    except Exception:
        status = "not exposed in Python"
    unreal.log("[U021Blueprint] %s generated=%s status=%s" % (path, generated.get_name(), status))
    if "ERROR" in status.upper():
        raise RuntimeError("Blueprint compile status is error: " + path)
unreal.log("[U021Blueprint] Checked %d Blueprints in memory; no packages saved." % len(paths))
