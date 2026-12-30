# Input-to-picture observer (diagnostic only)

This optional emulator observer records unmodified guest instructions and every completed software-rendered dual-screen frame. It adds no emulated instructions, writes, timer allocation or debugger stops. It uses the same normalized system-cycle scale for ARM7 and ARM9; each point is the pre-execution timestamp of its verified instruction. Frame timestamps are end-of-frame system timestamps, not the first changed scanline. CPU scheduler skew must not be interpreted as a cross-CPU causal reversal. Host input delivery and guest input sampling remain separate.

Install into a new exported copy of the isolated reset/ipcsync emulator with `python3 install.py /absolute/private/source`, compile with JIT disabled, and use software rendering. Do not replace the accepted emulator. Calibration against existing timer intervals and native captures is required before reporting timing as accepted. The observer may slow host execution; guest cycles do not include host disk writes. Drive follow-up input from guest milestones, not host sleeps, for motion/reversal tests.

Set `MELONDS_HOME_OBSERVER` to an absolute text config path before launch:

```
output /absolute/new/output-prefix
frames 600
# point cpu pc(hex) width opcode(hex) register mask(hex) value(hex) trigger label
point 1 037e23d0 2 881b 2 284 0 1 input_sample
point 1 037e25a4 2 f000 -1 0 0 0 commit_mutex_held
```

The example points are specific to AM's standard ARM7 ELF, and are NOT a universal profile. CPU0 is ARM9; CPU1 is ARM7. A point's opcode and ARM/Thumb width must match before a register filter is considered. Trigger starts recording and retains the immediately preceding completed frame. There is no later redefinition of commitment. Profiles must separately identify input sampled, accepted/locked request, publication, final pose and interactive/live successor. Actual visible motion and unintended frames are classified from the recorded pictures, not inferred from a function name.

Output is exclusive-create `<prefix>.jsonl` plus `<prefix>.rgba`. Each frame has two contiguous256x192 native-u32 framebuffers (top then bottom); convert according to the software renderer's verified channel ordering. No resize/filtering is applied. A `complete` record and exact raw byte count are mandatory: no completion means incomplete evidence. Bounds are1800frames and8192point records. Wrong opcodes, missing pre-input frame, unavailable/accelerated framebuffer, duplicate points and write errors fail loudly. Instrumentation is opt-in and single-instance only.

Current status: source implementation; host/compile/native validation and reviewed per-build point profile pending. It does not repair Home rendering or satisfy the transition acceptance gate.
