import re
from pathlib import Path
root=Path('Saved/RequestedRepairs')
for name in ['BPLM_AptAlley','BPLM_SaApartment','L3_SaApartmentD1','BP_Player_Sa','BPLM','AC_NotesComponent','PC_Game_VTG','BP_0FixedCamera']:
    raw=(root/(name+'.copy')).read_bytes();text=raw.decode('utf-16' if raw.startswith(b'\xff\xfe') else 'utf-8-sig').replace('\r\n','\n')
    nodes={}
    for match in re.finditer(r'^      Begin Object Name="([^"]+)" ExportPath="([^"]+)"\n(.*?)^      End Object',text,re.M|re.S):
        key,path,body=match.groups()
        if ':EventGraph.' not in path:
            graph=path.rsplit(':',1)[-1].split('.')[0]
            key=graph+':'+key
        label=re.search(r'(?:CustomFunctionName|FunctionReference|VariableReference|EventReference)=(.*)',body)
        pins=[]
        for line in body.splitlines():
            if 'CustomProperties Pin' not in line:continue
            pin=re.search(r'PinName="([^"]+)"',line)
            if not pin:continue
            links=re.search(r'LinkedTo=\((.*?)\),PersistentGuid',line)
            value=re.search(r'Default(?:Value|Object)="([^"]*)"',line)
            if ('PinCategory="exec"' in line and 'EGPD_Output' in line) or ((value or links) and pin[1] not in ['__WorldContext']):
                pins.append(pin[1]+' -> '+(links[1] if links else value[1] if value else ''))
        nodes[key]=(label[1] if label else '',pins)
    lines=[]
    for key,(label,pins) in nodes.items():lines.append(key+' '+label+'\n  '+'\n  '.join(pins))
    (root/(name+'.summary.txt')).write_text('\n'.join(lines),encoding='utf-8')
