#!/usr/bin/env python3
"""Chosen cameras are default; the only other product mode is shared fallback."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess,tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[2];src=root/'romsel_dsimenutheme/arm9'
with tempfile.TemporaryDirectory(prefix='camera-kind-') as tmp:
 for shared in (0,1):
  # No define in the first build: prove the shipping default itself.
  flags=['clang++','-std=c++17','-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+str(src/'source'),'-I'+str(src/'include')]
  if shared:flags+=['-DNAV_SHARED_CAMERA=1']
  exe=Path(tmp)/f'projection-{shared}'
  subprocess.run(flags+[str(root/'tools/stage-camera/projection-test.cpp'),'-o',str(exe)],check=True)
  subprocess.run([str(exe)],check=True)
  ground=Path(tmp)/f'ground-{shared}'
  subprocess.run(flags+[str(root/'tools/host-tests/stage_ground_test.cpp'),'-o',str(ground)],check=True)
  subprocess.run([str(ground)],check=True)
  # The Home guest must load the same bytes its compiled frame offsets use.
  dump=Path(tmp)/'back-bytes.cpp'
  dump.write_text('#include "navBackArrowFrames.h"\n#include <cstdio>\nint main(){return std::fwrite(NavBackArrowFrames::Bytes,1,NavBackArrowFrames::Bytes_size,stdout)==NavBackArrowFrames::Bytes_size?0:1;}\n')
  exe=Path(tmp)/f'back-{shared}'
  subprocess.run(flags+[str(dump),'-o',str(exe)],check=True)
  compiled=subprocess.check_output([str(exe)])
  storage=Path(tmp)/f'storage-{shared}'
  subprocess.run(['python3','-B',str(root/'tools/home-guest/make-guest-storage.py'),str(root),str(storage)]+(['--shared-camera'] if shared else []),check=True)
  assert compiled==(storage/'backarrow.bin').read_bytes(),'Home guest bytes do not match compiled Back frame table'
  assert len(compiled)==(92763 if shared else 84953),'unexpected selected Back sheet'
 assert not (src/'include/navBackArrowCameraB.h').exists(),'unused B sheet remains in product'
print('PASS nav_camera_kind: selected defaults, shared fallback ABI, 41580 vertices/seams, both ground sweeps, matching normal/Home guest Back bytes')
