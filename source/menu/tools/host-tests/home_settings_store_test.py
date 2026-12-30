#!/usr/bin/env python3
"""Focused source/host settings integration; no ARM compiler or emulator."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import argparse,pathlib,subprocess,hashlib,json,tempfile
p=argparse.ArgumentParser();p.add_argument('--bootstrap',type=pathlib.Path,help='without it only the menu\'s own store is checked');p.add_argument('--output',type=pathlib.Path);p.add_argument('--lookup-only',action='store_true');a=p.parse_args()
r=pathlib.Path(__file__).resolve().parents[2];s=(a.bootstrap or r).resolve();scratch=tempfile.TemporaryDirectory();q=(a.output or pathlib.Path(scratch.name)).resolve();q.mkdir(parents=True,exist_ok=True);(q/'shim').mkdir(exist_ok=True);(q/'shim/malloc.h').write_text('#include <stdlib.h>\n');results=[]
def run(name,cmd,cwd):
 z=subprocess.run([str(x) for x in cmd],cwd=cwd,text=True,capture_output=True);(q/(name+'.log')).write_text(z.stdout+z.stderr);print(name,z.returncode,z.stdout.strip());results.append({'name':name,'command':[str(x) for x in cmd],'returncode':z.returncode});
 if z.returncode:raise SystemExit(z.stderr or z.stdout or name)
common=['clang++','-std=c++17','-Dvasiprintf=vasprintf','-Wall','-Wextra','-fsanitize=address,undefined','-I',r/'universal/include','-isystem',q/'shim']
sources=[r/'universal/source/common'/f for f in ['inifile.cpp','stringtool.cpp','homeSettingsStore.cpp']]
tests=[('store','home_settings_store_test.cpp',[]),('guest-store','home_settings_guest_store_test.cpp',['-DHOME_GUEST','-DHG_HOST_TEST','-I',r/'universal/home_guest/include','-I',s/'retail/common/include'])]
if not a.bootstrap: tests=tests[:1]
if a.lookup_only: tests=[('lookup','home_settings_lookup_test.cpp',['-DHOME_GUEST','-DHG_HOST_TEST','-I',r/'universal/home_guest/include','-I',s/'retail/common/include'])]
for name,test,flags in tests:
 run(name+'-compile',common+flags+[r/'tools/host-tests'/test]+(sources[:2] if a.lookup_only else sources)+['-o',q/(name+'-test')],r);run(name,[q/(name+'-test')],r)
if not a.bootstrap and not a.lookup_only: raise SystemExit(0)
if a.lookup_only:
 (q/'LOOKUP-RESULT.json').write_text(json.dumps({'checks':results,'scope':'actual guest store + unchanged ARM7 transaction; ASan/UBSan'},indent=2)+'\n');raise SystemExit(0)
for name,test,extra in [('service','home_settings_service_test.c',[]),('map','home_settings_map_test.c',[s/'retail/bootloaderi/source/arm7/homeProtectBuilder.c'])]:
 run(name+'-compile',['clang','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',s/'retail/common/include',s/'tests'/test]+extra+['-o',q/(name+'-test')],s);run(name,[q/(name+'-test')],s)
for name,script,cwd in [('driver',s/'tests/home_settings_driver_test.py',s),('prepare',s/'tests/home_settings_prepare_test.py',s),('page',r/'tools/host-tests/home_settings_page_test.py',r),('runtime',r/'tools/host-tests/home_settings_runtime_test.py',r)]:run(name,['python3',script,q],cwd)
run('ordinary-ini',['python3',r/'tools/host-tests/inifile_inplace_save_test.py'],r)
# Settings records are shared verbatim. The two guest headers have local
# helpers and names for spare words. Compare their actual ARM layouts and
# every shared constant, including the POWER and brightness operations.
def contract(header):
    cmd=['clang','--target=arm-none-eabi','-mcpu=arm946e-s','-std=c11','-x','c',str(header)]
    def output(*args):return subprocess.check_output(cmd+list(args),text=True)
    fields=output('-fsyntax-only','-Xclang','-fdump-record-layouts-complete')
    assert 'struct HomeGuestKeys' in fields and 'struct HomeGuestBoot' in fields
    fields=fields.replace('20 |   uint32_t[1] reserved\n','20 |   uint32_t reserved0\n')
    fields=fields.replace('28 |   uint32_t reserved1\n','28 |   uint32_t reserved\n')
    definitions={line.split()[1]:line.split(None,2)[-1] for line in output('-dM','-E').splitlines()
                 if line.startswith('#define HGA_')}
    return fields,definitions
layout,menu=contract(r/'universal/home_guest/include/homeGuestAbi.h')
other,loader=contract(s/'retail/common/include/homeGuestAbi.h')
assert layout==other, 'guest ARM records differ'
assert menu.keys()-loader.keys() <= {'HGA_PEN_NO_BUS','HGA_PEN_NO_FACE','HGA_GUEST_F_BELOW','HGA_DISP_BELOW'}
assert loader.keys()-menu.keys() <= {'HGA_POWER_DOWN_FRAMES'}
shared=menu.keys() & loader.keys()
assert {'HGA_SD_BRIGHTNESS','HGA_KEY_POWER_DOWN','HGA_SD_HOP_LAST'} <= shared
for key in sorted(shared):assert menu[key]==loader[key],(key,menu[key],loader[key])
print('PASS guest ARM record layouts and',len(shared),'shared constants')
pairs=[('universal/include/common/homeSettingsRecord.h','retail/common/include/homeSettingsRecord.h'),('universal/include/common/homeSettingsStoreFormat.h','retail/common/include/home_settings_store.h')]
for x,y in pairs:assert (r/x).read_bytes()==(s/y).read_bytes(),(x,y)
result={'scope':'source-host only; ARM/link/native/resume not run','checks':results,'shared_guest_constants':len(shared),'identical_headers':pairs,'sha256':{str(x):hashlib.sha256(x.read_bytes()).hexdigest() for x in sources}};(q/'HOST-RESULT.json').write_text(json.dumps(result,indent=2)+'\n');print('PASS settings headers byte-identical')
