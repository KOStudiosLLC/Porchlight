#!/usr/bin/env python3
"""Porchlight on a memory card: put it on, look after the games, take it off. Asks in plain words; needs nothing but Python 3.9.

    setup.py                                  asks everything
    setup.py CARD [put | games | off]         goes straight there; "games --help" shows what the part for the games can do
"""
import os, re, sys
from pathlib import Path
HERE = Path(getattr(sys, '_MEIPASS', '') or Path(__file__).resolve().parent)
for x in (HERE, HERE.parent / 'library', HERE.parents[1] / 'installer' if len(HERE.parents) > 1 else HERE): sys.path.append(str(x))     # one folder in a release; the workshop's three
import card as disk, helper, kit
from card import Fail
from helper import Stop, choose, yes
NAME = 'Porchlight'
def called(v): return re.sub(r'^(?:0\.3-)?beta-?(\d+)$', r'Beta \1', v, flags=re.I)      # the first three were 0.3-beta1 to 0.3-beta3

def kit_folder():
    """The folder "kit" of the download: beside this program, or beside its folder."""
    at = Path(sys.executable).parent if getattr(sys, 'frozen', False) else HERE
    for p in (Path(os.environ['PORCHLIGHT_KIT']) if os.environ.get('PORCHLIGHT_KIT') else at / 'kit', at / 'kit', at.parent / 'kit'):
        if (p / 'kit.json').is_file(): return p
    raise Fail('The folder "kit" is missing beside this program. Please unpack the whole download and start it from there.')

def lines():
    """say(text) for the steps: "... (3 of 60)" goes on in one line in a window, and only its first and last are written into a file."""
    last = ['']
    def say(text):
        head, _, count = text.partition(' ('); live = sys.stdout.isatty()
        if live: print(('\r' if head == last[0] else '\n' if last[0] else '') + '  ' + text + ' ' * 6, end='', flush=True)
        elif head != last[0] or count.split(' ')[0] == count.rstrip(')').split(' ')[-1]: print('  ' + text, flush=True)
        last[0] = head
    return say

def official(card, k):
    """The unpacked TWiLight Menu++, for a card that has none yet."""
    print('\n%s is made on top of TWiLight Menu++, which this card does not have yet. You need %s.\n%s' % (NAME, k['official']['name'], k['official']['how'].split(', version')[0] + '.'))
    print('Unpack that file on this computer, drag the unpacked folder in here and press Enter. Enter alone goes back.', flush=True)
    while True:
        try: said = input('> ').strip()
        except EOFError: raise Stop() from None
        if not said: return None
        p = Path(said.strip('"\'').replace('\\ ', ' ') if os.name != 'nt' else said.strip('"')).expanduser()
        for q in (p, *(x for x in (p.iterdir() if p.is_dir() else ()) if x.is_dir())):                  # unpacking often makes a folder in a folder
            if disk.has(q, '_nds') and (q / '_nds/TWiLightMenu').is_dir(): return q
        print('That is not it: there should be a folder "_nds" in it. Try again, or press Enter to go back.', flush=True)

def confirm_change(card, question, replacement=None):
    n = kit.waiting_games(card, replacement)
    if not n: return yes(question)
    print('\nYou have ' + helper.many(n, 'suspended game') + '. Continuing may lose progress since your last in-game save.')
    print('To keep that progress, choose No, return to the DSi, save in each game and close it first.')
    return yes('Continue without saving?')

def put(card):
    kind = disk.system(card)
    if kind == 'exfat': raise Fail('This card is formatted as exFAT, which a DSi cannot read. It has to be FAT32. Formatting erases everything on the card, so copy it to this computer first; on Windows, cards over 32 GB need a separate formatting program.')
    at = kit_folder(); k = kit.read_kit(at); r = kit.look(card); folder = None
    if r['state'] == 'empty':
        folder = official(card, k)
        if folder is None: return
    r = kit.look(card, at, folder)
    for x in r['notes']: print('  ' + x)
    if r['problems']: raise Fail('\n'.join(r['problems']))
    if not r['needed']: print('\n%s %s is on this card and complete. There is nothing to do.' % (NAME, called(r['version']))); return
    print('\n%s %s goes on the card. Your games, saves and settings stay as they are, and every file that is replaced is kept, so you can take it off again.\nIt takes a few minutes; leave the card in until it says "Done".' % (NAME, called(k['version'])))
    if not confirm_change(card, 'Go on?', k): return
    kit.install(card, at, lines(), folder); made = helper.Made(card / helper.MENU); helper.fronts(card, helper.read(card, made.menu, made)[0]); print('\n\n%s is on the card. Eject it, put it in your DSi and start it as you always do.' % NAME)

def off(card):
    print('\n%s comes off, and TWiLight Menu++ is as it was before. This clears suspended games stored by Porchlight. Your games, in-game saves, box art, previews and settings stay.' % NAME)
    if confirm_change(card, 'Take it off?'):
        for x in ['', *kit.undo(card, lines())]: print('  ' + x if x else '\n')
        print('\n%s is off the card.' % NAME)
def games(card, words=('--tidy',)): o = helper.options([str(card), *words]); helper.look_after(o)     # --tidy: offers to remove what is left over from games that are gone

def on(card, what, *more):
    """what(card), and in plain words when the card is pulled out meanwhile. Its folder can stay behind, empty."""
    was = Path(card).stat().st_dev
    try: return what(card, *more)
    except (Fail, OSError) as e:                                           # a card that is gone is also why a file did not arrive
        try: gone = Path(card).stat().st_dev != was
        except OSError: gone = True
        raise Fail('The card is gone. Put it back in and run this again; it goes on where it stopped.' if gone else str(e)) from None

def said(r):
    return {'empty': 'This card has no TWiLight Menu++ yet.', 'twilight': 'This card has TWiLight Menu++, without %s.' % NAME, 'ours': '%s %s is on this card.' % (NAME, called(r['version'])),
            'half': '%s is on this card, but not all of it: %s' % (NAME, 'putting it on was interrupted, or some of its files were replaced.')}[r['state']]
def main():
    words = sys.argv[1:]
    if words and words[0] in ('-h', '--help'): print(__doc__); return
    if words and words[0] == '--make-preview':                             # the packed program is its own Python for the preview maker
        import runpy; sys.argv = ['dsclip.py', *words[1:]]; sys.path.insert(0, str(HERE / 'maker')); runpy.run_path(str(HERE / 'maker/dsclip.py'), run_name='__main__'); return
    if len(words) > 1:
        card = disk.top(words[0])
        if words[1] not in ('put', 'games', 'off'): raise Fail('"%s" is none of: put, games, off.' % words[1])
        return on(card, games, words[2:]) if words[1] == 'games' else on(card, {'put': put, 'off': off}[words[1]])
    print(NAME + ' for the Nintendo DSi\n'); card = disk.top(words[0]) if words else None
    while True:
        card = card or helper.pick(); r = kit.look(card); print('\n%s\n%s' % (card, said(r)))
        ways = {'empty': dict(put='Put %s on the card' % NAME), 'twilight': dict(put='Put %s on the card' % NAME), 'ours': dict(games='Look after my games', put='Check it, or bring it up to date', take='Take it off'), 'half': dict(put='Finish it', take='Take it off')}[r['state']]
        way = choose('What would you like to do?', **ways, other='Another card', quit='Stop')
        if way == 'quit': return
        if way == 'other': card = None; continue
        try: on(card, {'put': put, 'games': games, 'take': off}[way])
        except Fail as e:
            if not Path(card).is_dir(): raise
            print('\nThis did not work: %s' % e)
if __name__ == '__main__': helper.run(main)
