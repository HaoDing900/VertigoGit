"""Imports CombatUI_AuxPump.png (256x256, cut down from the 791px original) as /Game/2DArt/UI/Combat/CombatUI_AuxPump.
Mips on: the HUD draws it at about 72px and a texture without them shimmers at that size.
Run: UnrealEditor-Cmd.exe Vertigo.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
"""
import unreal, os

unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.Enable 0")
task = unreal.AssetImportTask()
task.filename = os.path.join(os.path.dirname(os.path.abspath(__file__)), "CombatUI_AuxPump.png")
task.destination_path, task.destination_name = "/Game/2DArt/UI/Combat", "CombatUI_AuxPump"
task.automated, task.replace_existing, task.save = True, True, False
task.factory = unreal.TextureFactory()
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
tex = unreal.load_asset("/Game/2DArt/UI/Combat/CombatUI_AuxPump")
assert tex
tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
tex.set_editor_property("never_stream", True)
tex.set_editor_property("srgb", True)
assert unreal.EditorAssetLibrary.save_loaded_asset(tex, False)
