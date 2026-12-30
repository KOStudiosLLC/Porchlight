#!/usr/bin/env python3
"""A game that is still open (the one Home stands over, and up to seven that wait on the card) is never moved, renamed, hidden or deleted, nor a folder that holds
one: every way to change files asks for the open games first, and answers "Close NAME first." Reads the menu's source; the refusal itself is nav_file_ops_busy_hide_test's,
the list common/homePlaces.h's."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, sys
from pathlib import Path
R = Path(__file__).resolve().parents[2]
S = R / 'romsel_dsimenutheme/arm9/source'
bad = []
def ok(what, is_so):
    print(('PASS ' if is_so else 'FAIL ') + what)
    if not is_so: bad.append(what)
ops = (S / 'navFileOpsMenu.cpp').read_text()
browse = (S / 'fileBrowse.cpp').read_text()
# 1. the planner is only made where the open games are asked for
elsewhere = [p.name for p in S.rglob('*.cpp') if p.name != 'navFileOpsMenu.cpp' and re.search(r'NavFileOps::Planner\s*\(', p.read_text(errors='replace'))]
ok('no plan is made past the list of open games: %s' % (elsewhere or 'none'), not elsewhere)
# 2. each plan that touches something there asks for it
for name in ('dropCreate', 'move', 'deleteGame', 'deleteFolder', 'moveAllOut', 'rename'):
    m = re.search(r'^FILES_COLD Outcome Behind::%s\(.*?^}' % name, ops, re.S | re.M)      # (Planner:: is the door to it)
    ok('Planner::%s asks which games are open' % name, bool(m) and 0 <= m[0].find('stillOpen({') < m[0].rfind('Planner(card, context)'))
# 3. hiding goes past the planner: asked in the prompt, before anything is chosen for good
at = browse.find('if (choice && navOpenStands(full))')
ok('hide, show and delete in the X prompt ask before they begin', 0 < at < browse.find('navFileOpsHiddenPath = full;'))
# 4. a new name is not typed for nothing
for call in ('navRenameFolder(folder, name)', 'navRenameFolder(path, navRenameSelected)'):
    i = browse.find(call); ok('asked before the keyboard opens: ' + call, i > 0 and 'navOpenStands(' in browse[max(0, i - 700):i])
# 5. a refused change ends in the page that closes, and that page changes nothing else
m = re.search(r'static void navCloseFirst\(\) \{.*?\n}', browse, re.S)
ok('one page, X closes, and nothing is queued by it', bool(m) and 'closeOpen(' in m[0] and 'navFileOpsQueue' not in m[0])
ok('every refusal for an open game comes to that page', 'refusal.why == NavFileOps::Why::Busy && !NavFileMenu::openHere().empty()) { navCloseFirst();' in browse)
sys.exit(bool(bad))
