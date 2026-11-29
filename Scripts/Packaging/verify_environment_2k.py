"""Reload modified textures and check persisted resolution limits."""
import json
from pathlib import Path
import unreal

project = Path(unreal.Paths.project_dir()).resolve()
rows = json.loads((project / 'Saved/QA/Environment2K-Applied.json').read_text(encoding='utf-8'))
checked = 0
for row in rows:
    if not row.get('applied'):
        continue
    texture = unreal.load_asset(row['path'])
    assert texture.get_editor_property('max_texture_size') == 2048, row['path']
    checked += 1
assert checked > 0
(project / 'Saved/QA/Environment2K-Verification.txt').write_text(
    'PASS: {} reloaded environment textures have persisted MaxTextureSize=2048. Cooked container sizes checked separately.\n'.format(checked), encoding='utf-8')
unreal.log('ENV_2K_VERIFY_PASS count=' + str(checked))
