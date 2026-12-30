"""start-room.py MENU9.elf : the start (booter/arm9/source/startHand.cpp) empties memory while the menu is loaded and keeps whole
512-byte pieces of it. The loader writes the menu's own path right behind its end: that has to lie in the last piece."""
import struct, sys
Need = 64                       # "sd:/_nds/TWiLightMenu/dsimenu.srldr" and room to spare
b = open(sys.argv[1], 'rb').read(); at, = struct.unpack_from('<I', b, 28); n, = struct.unpack_from('<H', b, 44)
ends = [p[3] + p[4] for p in (struct.unpack_from('<8I', b, at + 32 * i) for i in range(n)) if p[0] == 1 and p[4]]
end = (max(ends) + 3) & ~3; room = -end % 512
if room < Need: sys.exit('start-room: the menu ends at %08X, %d bytes before the next 512; %d are needed. Build again with START_PAD=%d.' % (end, room, Need, room + 4))
print('start-room: %d bytes behind the menu (%08X)' % (room, end))
