"""Compare actual compressed container bytes for the changed texture packages."""
import csv
import json
from collections import defaultdict
from pathlib import Path

project = Path(__file__).resolve().parents[2]
qa = project / 'Saved/QA'

def sizes(path):
    result = defaultdict(int)
    with path.open(encoding='utf-8-sig') as stream:
        for row in csv.DictReader(stream, skipinitialspace=True):
            result[row['Filename'].strip().rsplit('.', 1)[0].casefold()] += int(row['CompressedSize'])
    return result

before = sizes(qa / 'MediaFix-IoStoreList.csv')
after = sizes(qa / 'Environment2K-IoStoreList.csv')
rows = []
for texture in json.loads((qa / 'Environment2K-Applied.json').read_text(encoding='utf-8')):
    if not texture.get('applied'):
        continue
    package = texture['path'].split('.')[0]
    filename = ('../../../Vertigo/Content/' + package[len('/Game/'):]).casefold()
    assert filename in before and filename in after, package
    rows.append(dict(package=package, before=before[filename], after=after[filename]))
assert len(rows) == 619
with (qa / 'Environment2K-CookedSizeComparison.csv').open('w', newline='', encoding='utf-8-sig') as stream:
    writer = csv.DictWriter(stream, fieldnames=['package', 'before', 'after'])
    writer.writeheader()
    writer.writerows(rows)
summary = dict(textures=len(rows), before=sum(r['before'] for r in rows),
               after=sum(r['after'] for r in rows),
               smaller=sum(r['after'] < r['before'] for r in rows))
assert summary['after'] < summary['before'], summary
(qa / 'Environment2K-CookedSizeSummary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
print(json.dumps(summary))
