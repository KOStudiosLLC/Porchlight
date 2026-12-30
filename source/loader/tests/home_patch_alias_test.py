"""Test the real installer's packed-file handling and protection of distinct chains."""
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
arm = root / 'retail/bootloaderi/source/arm7'
body = (arm / 'homeGuestInstall.c').read_text()
helpers = body[body.index('static u32 presentCluster'):body.index('static void installProtection')]
fixture = (root / 'tests/home_settings_map_test.c').read_text()
code = fixture[:fixture.index('int main(void)')] + '''
typedef uint32_t u32;
static u32 ndsBootstrapCluster = 1000;
#define CLUSTER_EOF 0x0fffffff
''' + helpers + '''
static int packed(unsigned file, unsigned offset) {
    HpbFile files[] = {{patchCluster(file, offset), 0}, {ndsBootstrapCluster, 0}};
    return hpbBuild((HsvProtect *)raw, sizeof raw, rd, 0, files, 2, &workspace);
}
int main(void) {
    setup();
    assert(!packed(1000, 64) && !build());
    assert(((HsvProtect *)raw)->runCount == 1);
    assert(packed(1000, 0) == HPB_CHAIN);  // standalone alias
    assert(packed(1001, 64) == HPB_CHAIN); // overlapping tail
    assert(packed(1001, 0) == HPB_CHAIN);
    assert(!packed(2, 64) && build() == HPB_CHAIN); // settings overlap
    assert(!packed(0, 0) && !build());
    assert(!packed(CLUSTER_EOF, 0) && !build());
    assert(!packed(0xffffffff, 0) && !build());
    for (int i=0; i<2; i++) fats[i][700]=0xffff;
    assert(!packed(700, 0) && ((HsvProtect *)raw)->runCount == 2 && !build());
    fats[1][1000]=0xffff;
    assert(packed(1000, 64) == HPB_FAT_COPY);
    puts("PASS packed reference once, standalone and partial overlaps rejected, separate chain protected, FAT mirror checked");
}
'''
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
source = out / 'home_patch_alias.c'
source.write_text(code)
binary = out / 'home_patch_alias'
subprocess.run(['cc', '-std=c11', '-O2', '-I', root / 'retail/common/include',
                source, arm / 'homeProtectBuilder.c', '-o', binary], check=True)
subprocess.run([binary.resolve()], check=True)
