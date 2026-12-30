"""Host checks only. No emulator or library input is needed."""
from copy import deepcopy
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import types
for name in ('rigx', 'soundclean'):   # the test machine's own programs: the verdict calls nothing of theirs
    sys.modules.setdefault(name, types.ModuleType(name))
from stall_twin import verdict, within

trial = dict(prefix_equal=True, starting_saves_equal=True, save_differences=[],
             resets=dict(trial=[], control=[]), states=dict(last=dict(sessions=1, supervisor=dict(refused=0))))
proof = dict(case='001/load', save_differences=[], resets=[], pauses=[[0, 1000, 400, '']],
             pauses_logged=1, frames=[1290, 1290], trial_against_plain=dict(frames=413, events=2),
             trial_against_stall_twin=dict(frames=413, events=0),
             sound=dict(compared=705916, different=0, normal_check=dict(tier='identical')),
             trial_sound_against_plain=[0, 225936, 0], trial_sound_against_stall_twin=[0, 225936, 0])
assert verdict(proof, trial) == 'pictures re-timed'
assert within([1, 100000, 2]) and not within([1, 99999, 2]) and not within([0, 0, 0])
for change in [dict(case='001/active'), dict(save_differences=['one']), dict(resets=[1]), dict(pauses_logged=0),
               dict(frames=[1290, 1289]), dict(trial_against_stall_twin=dict(frames=412, events=0)),
               dict(trial_against_stall_twin=dict(frames=413, events=1)),
               dict(trial_sound_against_stall_twin=[0, 225935, 0]),
               dict(trial_sound_against_stall_twin=[1, 225936, 3]),
               dict(trial_sound_against_stall_twin=[3, 225936, 1])]:
    assert verdict({**proof, **change}, trial) == 'not reproduced', change
for change in [dict(prefix_equal=False), dict(starting_saves_equal=False), dict(save_differences=['one']),
               dict(resets=dict(control=[], trial=[3])), dict(states={}),
               dict(states=dict(last=dict(sessions=1, supervisor=dict(refused=1))))]:
    assert verdict(proof, {**trial, **change}) == 'not reproduced', change
combined = deepcopy(proof)
combined['sound'].update(different=246455, normal_check=dict(tier='shift'))
assert verdict(combined, trial) == 'pictures and sound re-timed'
combined['sound']['normal_check']['tier'] = 'fail'
assert verdict(combined, trial) == 'not reproduced'
print('PASS complete loading pairs, sound tolerance, coverage, pauses, resets and saves')
