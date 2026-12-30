"""Test Setup through the shipped launcher with disposable cards only.
test_recovery.py DOWNLOAD UNPACKED_OFFICIAL
"""
import hashlib, json, os, shutil, subprocess, sys, tempfile
from pathlib import Path
download, official = [Path(p).resolve() for p in sys.argv[1:]]
launcher = download / {'win32': 'Start on Windows.bat', 'darwin': 'Start on Mac.command'}.get(sys.platform, 'start-on-linux.sh')
def run(card, *keys):
    cmd = ['cmd','/c',str(launcher)] if os.name=='nt' else [str(launcher)]
    result = subprocess.run(cmd, input='\n'.join((str(card), *keys, 'q', '', '')), text=True, encoding='utf-8', errors='replace',
                            capture_output=True, timeout=120, env=dict(os.environ, PORCHLIGHT_NO_CARDS='1', PYTHONDONTWRITEBYTECODE='1'))
    text = result.stdout + result.stderr
    if result.returncode or 'Traceback' in text: sys.exit('launcher failed: '+text[-450:])
    return text
def snapshot(d):
    return {p.relative_to(d).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in d.rglob('*') if p.is_file()}
problems=[]
def expect(ok, what):
    print('PASS' if ok else 'FAIL',what,flush=True)
    if not ok: problems.append(what)
with tempfile.TemporaryDirectory(prefix='Porchlight restart ') as tmp:
    card=Path(tmp)/'Test Card'
    shutil.copytree(official,card)
    settings=card/'_nds/TWiLightMenu/settings.ini'
    record=card/'_nds/TWiLightMenu/setup/made.json'
    original=snapshot(card)
    run(card,'p','y')
    first=settings.read_bytes()
    home=card/'_nds/nds-bootstrap/home'
    slots=[(home/('%s%d.bin' % (part,i)),size) for i in range(1,8) for part,size in [('page',0x600000),('wait',13568*512)]]
    expect(all(path.is_file() and path.stat().st_size==size for path,size in slots), 'seven slots prepared by the packaged launcher')
    # The payload is already in place. The final write to mark it done did not land.
    data=json.loads(record.read_text(encoding='utf-8'))
    data['state']='half'
    record.write_text(json.dumps(data),encoding='utf-8')
    before=snapshot(card)
    s=run(card,'p','n')
    expect('There is nothing to do' not in s and snapshot(card)==before,'interrupted install offers repair and respects No')
    s=run(card,'p','y')
    expect(json.loads(record.read_text(encoding='utf-8'))['state']=='done' and 'is on the card. Eject it' in s,'repair completes the interrupted final write')
    expect('There is nothing to do' in run(card,'p'),'completed install still skips a repeat')
    run(card,'t','y')
    expect(snapshot(card)==original,'removal restores the card after repair')
    home.mkdir(parents=True, exist_ok=True)
    (home/'wait4.bin').write_bytes(b'pre-existing slot')
    (home/'start.bin').write_bytes(b'pre-existing file')
    settings.write_bytes(first)
    before=snapshot(card)
    run(card,'p','y')
    run(card,'t','y')
    expect(snapshot(card)==before,'pre-existing settings, slot and start file survive removal')
if problems: sys.exit('failed checks: '+', '.join(problems))
