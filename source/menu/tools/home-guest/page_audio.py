"""Convert Settings' two existing Impulse Tracker assets for Home's mono stream.

There is no second music processor during a pause. Read the original module at
build time, using the playback volume and tempo from Settings. Accept only the
features used in these files. A changed source requiring another feature must
fail the build instead of quietly dropping an instrument or effect.
"""
import array
import struct
import sys
from pathlib import Path

RATE = 16000

def require(test, why):
    if not test:
        raise ValueError(why)

def words(data, pos, count=1):
    return struct.unpack_from('<%dI' % count, data, pos)

def sample(data, at):
    require(data[at:at+4] == b'IMPS', 'missing sample')
    if not data[at+18] & 1:
        return None
    require(data[at+18] == 19 and data[at+46] == 1, 'expected a signed, mono 16-bit sample with a forward loop')
    size, begin, end, hz = words(data, at + 48, 4)
    offset, = words(data, at + 72)
    require(begin < end <= size and hz and offset+size*2 <= len(data), 'sample outside module')
    pcm = array.array('h', data[offset:offset+size*2])
    if sys.byteorder != 'little':
        pcm.byteswap()
    return pcm, begin, end, hz, data[at+17], data[at+19]

def instrument(data, at):
    require(data[at:at+4] == b'IMPI', 'missing instrument')
    require(data[at+17:at+20] == bytes([2,1,2]) and not any(data[at+26:at+28]), 'new voice or randomisation mode')
    require(data[at+304] == 5 and not data[at+386] and not data[at+468], 'new instrument envelope mode')
    sustain, end = data[at+308:at+310]
    shape = [struct.unpack_from('<BH',data,at+310+3*i) for i in range(data[at+305])]
    require(shape and shape[0][1] == 0 and sustain == end and end < len(shape), 'volume envelope')
    envelope = [shape[0][0]]
    for (lo,x),(hi,y) in zip(shape,shape[1:]):
        require(x < y and y < 4096, 'bad envelope points')
        envelope.extend(lo + (hi-lo)*i//(y-x) for i in range(1,y-x+1))
    return data[at+64:at+304], data[at+24], envelope, shape[sustain][1], struct.unpack_from('<H',data,at+20)[0]

def pattern(data, at):
    if not at:
        yield from [[]]*64
        return
    size, rows = struct.unpack_from('<HH',data,at)
    p = at+8
    end = p+size
    mask = [0]*64
    previous = [[None]*4 for _ in mask]
    for _ in range(rows):
        row = []
        while True:
            require(p < end, 'short pattern')
            tag = data[p]
            p += 1
            if not tag:
                break
            ch = (tag-1) & 63
            if tag & 128:
                mask[ch] = data[p]
                p += 1
            fields = [None]*4
            for t in range(4):
                if mask[ch] & (1 << t):
                    previous[ch][t] = data[p] if t < 3 else tuple(data[p:p+2])
                    p += 1 + (t == 3)
                if mask[ch] & (17 << t):
                    fields[t] = previous[ch][t]
            pitch, inst, volume, effect = fields
            cmd, arg = effect or (0,0)
            require(volume is None or volume <= 64, 'unsupported volume command')
            require(cmd in (0,6,20,24) or (cmd == 19 and arg >> 4 in (12,13)), 'unsupported effect')
            row.append((ch,pitch,inst,volume,cmd,arg))
        yield row
    require(p == end, 'pattern has unused bytes')

class Voice:
    def __init__(self, inst, pcm, note, gain):
        self.pcm, begin, end, hz, scale, self.volume = pcm
        self.end, self.loop = end << 16, (end-begin) << 16
        self.position = self.time = 0
        self.step = hz * (65536/RATE) * 2**((note-60)/12)
        _, level, self.envelope, self.sustain, self.fade = inst
        self.gain = level * scale * gain
        self.release = False
        self.fader = 1024

    def mix(self, buf):
        env = self.envelope[self.time]
        if self.time != self.sustain or self.release:
            self.time = min(self.time+1,len(self.envelope)-1)
        if self.release:
            self.fader = max(0,self.fader-self.fade)
        if not self.fader or (not env and self.time == len(self.envelope)-1):
            return False
        scale = self.gain * self.volume * env * self.fader
        pos, step, pcm = self.position, round(self.step), self.pcm
        for i in range(len(buf)):
            if pos >= self.end:
                pos -= ((pos-self.end)//self.loop+1)*self.loop
            buf[i] += pcm[pos >> 16] * scale
            pos += step
        self.position = pos
        return True

def render(path, destination, speed, volume):
    data = path.read_bytes()
    require(data[:4] == b'IMPM' and struct.unpack_from('<H',data,44)[0] & 12 == 12, 'IT module with linear slides and instruments required')
    orders, ni, ns, np = struct.unpack_from('<4H',data,32)
    table = words(data,192+orders,ni+ns+np)
    instruments = [None]+[instrument(data,p) for p in table[:ni]]
    samples = [None]+[sample(data,p) for p in table[ni:ni+ns]]
    patterns = [list(pattern(data,p)) for p in table[ni+ns:]]
    ticks, tempo = data[50:52]
    require(ticks and tempo >= 32, 'invalid clock')
    channels = [None]*64
    last_inst, slides = [0]*64, [0]*64
    voices = []
    out = array.array('h')
    # Each of sample, channel, instrument, envelope, global, module and
    # fade volume has its own scale. Reserve headroom for simultaneous voices.
    unity = 64*64*128*64*64*128*1024*1024*2
    clock = 0.
    for number in data[192:192+orders]:
        if number == 255: break
        if number == 254: continue
        require(number < np, 'order outside pattern table')
        for row in patterns[number]:
            for tick in range(ticks):
                for ch, pitch, which, level, cmd, arg in row:
                    if cmd == 20:
                        if arg >= 32 and not tick: tempo = arg
                        elif arg < 32 and tick: tempo = min(255,max(32,tempo+(arg-16 if arg>=16 else -arg)))
                    trigger = (arg & 15) if cmd == 19 and arg >> 4 == 13 else 0
                    if tick == trigger:
                        if which: last_inst[ch] = which
                        if pitch is not None:
                            old = channels[ch]
                            if old:
                                if pitch == 254: old.fader = 0
                                else: old.release = True
                            if pitch < 120:
                                inst = instruments[last_inst[ch]]
                                require(inst is not None, 'note has no instrument')
                                mapped, index = inst[0][2*pitch:2*pitch+2]
                                gain = data[128+ch] * data[48] * volume
                                require(index and samples[index] and mapped < 120, 'unmapped note')
                                channels[ch] = Voice(inst, samples[index], mapped, gain)
                                voices.append(channels[ch])
                            else:
                                require(pitch >= 253, 'unsupported note event')
                                channels[ch] = None
                        if channels[ch] and level is not None: channels[ch].volume = level
                    voice = channels[ch]
                    if not voice: continue
                    if cmd == 19 and arg >> 4 == 12 and tick == arg & 15:
                        voice.fader = 0
                        channels[ch] = None
                    if cmd == 6:
                        if arg: slides[ch] = arg
                        slide = slides[ch]
                        if slide < 224 and tick: voice.step *= 2**(slide/192)
                        elif slide >= 224 and not tick: voice.step *= 2**((slide&15)/(192 if slide>=240 else 768))
                    # X is pan only. Home's music stream is mono.
                clock += RATE * 2.5 * 1024 / (tempo * speed)
                buf = [0] * (round(clock)-len(out))
                voices = [v for v in voices if v.mix(buf)]
                out.extend(max(-32768,min(32767,x//unity)) for x in buf)
                require(len(out) <= RATE*240, 'unexpected playback length')
    require(len(out) >= RATE and any(out), 'silent or missing module')
    if sys.byteorder != 'little': out.byteswap()
    destination.write_bytes(out.tobytes())

def prepare(root, folder):
    # Same choices as settings/arm9/source/soundeffect.h::playBgMusic.
    for name, tempo, level in [('settings',1900,500), ('settings3D',1024,1000)]:
        try:
            render(root / 'settings/music' / (name + '.it'), folder / (name + '.pcm'), tempo, level)
        except (OSError, ValueError, IndexError, struct.error) as e:
            raise SystemExit('Settings music, '+name+': '+str(e))

if __name__ == '__main__':
    prepare(Path(sys.argv[1]), Path(sys.argv[2]))
