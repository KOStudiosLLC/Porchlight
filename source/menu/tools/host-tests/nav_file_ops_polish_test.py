#!/usr/bin/env python3
"""Actual title/card/preview code under sanitizers, with required failing controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, tempfile
ROOT=Path(__file__).resolve().parents[2]
ARM=ROOT/'romsel_dsimenutheme/arm9'
with tempfile.TemporaryDirectory(prefix='fileops-polish-') as tmp:
    tmp=Path(tmp)
    inc=['-I'+str(ROOT/'tools/host-tests/shim'),'-I'+str(ARM/'include'),'-I'+str(ARM/'source'),'-I'+str(ROOT/'universal/include')]
    flags=['-std=c++17','-g','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-Wall','-Wextra','-Werror']
    obj=tmp/'ini.o'
    subprocess.run(['c++',*flags,'-w',*inc,'-c',str(ROOT/'universal/source/common/inifile.cpp'),'-o',str(obj)],check=True)
    variants=[('real',None,None,None),
        ('first-line-only','navGameTitle.h'," text.erase(text.find_last_not_of(blank, cut) + 1);"," text.erase(text.find(u'\\n'));"),
        ('rubbish-as-title','navGameTitle.h',' if (rubbish(text)) text.clear();\n',''),
        ('raw-filename-fallback','navGameTitle.h','return dot == name.npos || dot == 0 ? name : name.substr(0, dot);','return name;'),
        ('always-filename','navFileOpsDisplay.h','Label label{known.empty() ? readTitle(join(folder,name)) : known, {}};','Label label{known.empty() ? readTitle(join(folder,name)) : known, name};'),
        ('never-disambiguate','navFileOpsDisplay.h','label.detail=name;','label.detail.clear();'),
        ('source-not-clash-target','navFileOpsDisplay.h','const bool clash=r.why==Why::NameTaken;','const bool clash=false;'),
        ('early-publication','navFolderPreview.cpp','if (pending[i].armed || (scan.stage != Stage::Idle && scan.slot == i)) return true;','if (false) return true;'),
        ('ignore-in-flight','navFolderPreview.cpp','pending[i].armed || (scan.stage != Stage::Idle && scan.slot == i)','pending[i].armed')]
    for name,file,old,new in variants:
        work=tmp/name;work.mkdir();(work/'files').mkdir()
        # Local copies ensure quoted includes use the mutated production header.
        for header in ('navGameTitle.h','navFileOpsDisplay.h'):
            (work/header).write_text((ARM/'include'/header).read_text())
        for source in ('navGameTitle.cpp','navFolderPreview.cpp'):
            (work/source).write_text((ARM/'source'/source).read_text())
        if file:
            path=work/file;text=path.read_text();assert text.count(old)==1,(name,old)
            path.write_text(text.replace(old,new))
        binary=work/'check'
        subprocess.run(['c++',*flags,'-Wno-unused-variable','-I'+str(work),*inc,
            str(ROOT/'tools/host-tests/nav_file_ops_polish_test.cpp'),str(work/'navGameTitle.cpp'),
            str(work/'navFolderPreview.cpp'),str(ARM/'source/navFileOpsCard.cpp'),str(obj),'-o',str(binary)],check=True)
        result=subprocess.run([str(binary),str(work/'files')],capture_output=True,text=True)
        if not file:
            print(result.stdout, end='');assert result.returncode==0,result.stderr
        else:
            assert result.returncode!=0 and 'Assertion' in result.stderr,(name,result.stdout,result.stderr)
            print('PASS caught negative control:',name,flush=True)
    browse=(ARM/'source/fileBrowse.cpp').read_text()
    formatter = 'const std::string question = replaceAll(STR_FO_DELETE_FOLDER, "%s", label.title);'
    prompt = ': navFileOpsQuestion(nonempty ? navFileOpsSay(out.refusal) : question,'
    # a game's prompt (hide first, delete behind a held A) names it by its title too
    game = '? navHideDeletePrompt(label.title, label.detail, wasHidden ? STR_FO_SHOW : STR_FO_HIDE,'
    def wired(text):
        pub=text[text.index('static int navRowInPlace('):text.index('static void navGamesRenewed(')]
        return (pub.index('navCarryRowHold(true') < pub.index('getFileInfo(scrn, contents, true)')
            < pub.index('while (NavFolderPreview::pendingInRange') < pub.index('navCarryRowHold(false')
            and 'iconUpdate(true, row[index].name.c_str(), picture.slot)' in pub
            and text.count(formatter) == 1 and text.count(prompt) == 1 and text.count(game) == 1
            and text.index(formatter) < text.index(prompt) and 'label.detail)' in text
            and 'if (fileOpsRefusal) navFileOpsQuestion(fileOpsRefusal)' in text
            and 'fileOpsCarriedTitle = navFileOpsTitleLine(CURPOS)' in text
            # the tile the carry is held over, open to receive it (carry dwell: `into`)
            and 'target.name, fileOpsCarriedTitle, navFileOpsTitleLine(into - PAGENUM * 40))' in text)
    assert wired(browse)
    for old,new in [('while (NavFolderPreview::pendingInRange','if (NavFolderPreview::pendingInRange'),
                    (formatter,formatter.replace('label.title','name')),('label.detail)','std::string())'),
                    ('fileOpsCarriedTitle = navFileOpsTitleLine(','fileOpsCarriedTitle = navFileOpsTitle('),
                    (prompt,prompt.replace(': question,', ': name,')),
                    (game,game.replace('label.title','name')),(game,game.replace('label.detail','std::string()'))]:
        assert browse.count(old) == 1, ('wiring mutation must be unique',old)
        try: caught=not wired(browse.replace(old,new))
        except ValueError: caught=True
        assert caught
    print('PASS publication order and delete/refusal wiring; 7 broken-wiring controls caught')
    # Icon banks never change size (a size change makes glTexImage2D move the
    # texture, and a row drawn the frame before shows the old pixels once).
    icons=(ARM/'source/graphics/iconHandler.cpp').read_text()
    def fixed(text):
        body=text[text.index('void glLoadIcon(int num, const u16 *_palette'):]
        body=body[:body.index('\n}\n')]
        return ('tex_height(TWL_TEX_HEIGHT)' in body and 'tex_height(texHeight)' not in body
                and '_tileCache[num],' in body and '(u8 *)_tiles' not in body)
    assert fixed(icons)
    for old,new in [('tex_height(TWL_TEX_HEIGHT), // sizeY','tex_height(texHeight), // sizeY'),
                    ('_tileCache[num],   // the bank','(u8 *)_tiles,   // the bank')]:
        assert icons.count(old)==1 and not fixed(icons.replace(old,new))
    print('PASS icon banks keep one 32x256 allocation fed from the bank cache; 2 broken-sizing controls caught')
