# Put the L4 "main investigation" VTG Story Checklist actor into BlackMarketStreet. Safe to run twice.
#   UnrealEditor-Cmd.exe Vertigo.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
import os
import unreal

MAP = '/Game/ThirdPerson/Maps/Street/BlackMarketStreet'
DIALOGUE = ('/Game/Narrative/Dialogues/Levels/L4BlackMarket/L4_BlackMarketInvestigation_Still_MainInvestigation'
            '.L4_BlackMarketInvestigation_Still_MainInvestigation_C')
START = 'L4_BlackMarketInvestigation_Still_MainInvestigation_DialogueNode_NPC_267'
CHECKLIST = 'L4.MainInvestigation'
ITEMS = ['L4.MainDlg1', 'L4.MainDlg2', 'L4.MainDlg3']
LABEL = 'StoryChecklist_L4MainInvestigation'
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'place_l4.result.txt')

lines = []
try:
    assert unreal.EditorLevelLibrary.load_level(MAP), 'could not load the map'
    actors = unreal.EditorLevelLibrary.get_all_level_actors()
    lines.append('actors in map: %d' % len(actors))
    mine = [a for a in actors if isinstance(a, unreal.VTGStoryChecklist)
            and str(a.get_editor_property('checklist_id')) == CHECKLIST]
    if mine:
        actor = mine[0]
        lines.append('already placed: %s' % actor.get_actor_label())
    else:
        # Next to the level manager, so it is easy to find in the viewport.
        managers = [a for a in actors if a.get_class().get_name().startswith('BPLM_BlackMarket')]
        assert len(managers) == 1, 'expected one BPLM_BlackMarket, found %d' % len(managers)
        where = managers[0].get_actor_location() + unreal.Vector(0, 150, 0)
        actor = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.VTGStoryChecklist, where)
        assert actor, 'spawn failed'
        actor.set_actor_label(LABEL)
        lines.append('placed at %s' % where)
    dialogue = unreal.load_object(None, DIALOGUE)
    assert dialogue, 'dialogue class not found'
    actor.set_editor_property('checklist_id', CHECKLIST)
    actor.set_editor_property('items', ITEMS)
    actor.set_editor_property('conclusion_dialogue', dialogue)
    actor.set_editor_property('start_from_id', START)
    actor.set_editor_property('priority', 0)
    assert unreal.EditorLevelLibrary.save_current_level(), 'save failed'
    lines.append('checklist_id=%s items=%s' % (actor.get_editor_property('checklist_id'),
                                              [str(i) for i in actor.get_editor_property('items')]))
    lines.append('dialogue=%s start=%s priority=%d pause=%.2f' % (
        actor.get_editor_property('conclusion_dialogue').get_name(), actor.get_editor_property('start_from_id'),
        actor.get_editor_property('priority'), actor.get_editor_property('pause_before_conclusion')))
    lines.append('OK saved')
except Exception as error:  # the commandlet swallows tracebacks; the result file is the only witness
    lines.append('FAILED: %r' % (error,))
with open(OUT, 'w', encoding='utf-8') as handle:
    handle.write('\n'.join(lines) + '\n')
