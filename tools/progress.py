import json,collections,sys
n=0;tools=collections.Counter();last=[];checks=[];names={}
for line in open(sys.argv[1],encoding='utf-8-sig',errors='replace'):
    try: d=json.loads(line)
    except Exception: continue
    c=(d.get('message') or {}).get('content'); c=c if isinstance(c,list) else []
    if d.get('type')=='assistant':
        n+=1
        for b in c:
            if b.get('type')=='tool_use': tools[b['name']]+=1; names[b['id']]=b; last.append(b['name']+' '+json.dumps(b['input'])[:140])
            elif b.get('type')=='text' and b['text'].strip(): last.append('TEXT '+b['text'].strip()[:500])
    elif d.get('type')=='user':
        for b in c:
            u=names.get(b.get('tool_use_id')) if b.get('type')=='tool_result' else None
            if u and 'shell' in u['name']:
                t=b.get('content'); t=t if isinstance(t,str) else json.dumps(t); checks.append((u['input'].get('command'),t))
    elif d.get('type')=='result': print('RESULT',json.dumps(d)[:600])
print(n,'assistant messages',dict(tools)); print('\n'.join(last[-10:])); print('--- shell runs',len(checks))
for c,t in checks: print('>>',c,'|',' / '.join(l.strip()[:150] for l in t.replace('\n','\n').split('\n') if 'tests,' in l or 'error C' in l or 'LNK1120' in l or 'denied' in l or 'declined' in l)[:400])
if checks: print('--- last output'); print(checks[-1][1][-1500:])
