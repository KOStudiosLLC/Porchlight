"""yubikey.py test PUBLIC OUT      one signature on a text that is no update, looked at with the public half; OUT gets both (no secret in it)
yubikey.py sign PUBLIC FOLDER   the signature on FOLDER/head.bin, which make_update.py --key left there; it goes to FOLDER/head.sig. Says first which version it is
yubikey.py lines PUBLIC         the public half as porchKeys.h holds it
The secret half of Porchlight's key for updates never leaves the YubiKey (slot 9C); each signature needs the PIN and a touch. Runs with the Python that ykman brings along, only in a
Terminal window of one's own: the PIN is typed here. A wrong PIN is not asked for again by itself: three of them lock it."""
import getpass, os, struct, sys
from pathlib import Path
SLOT_BYTES = 960                # what the DSi checks: the first 960 bytes of an update (make_update.py, head)
def own_window():
    if not (sys.stdin.isatty() and sys.stdout.isatty()) or any(os.environ.get(x) for x in ('CLAUDECODE', 'CLAUDE_CODE_ENTRYPOINT')): sys.exit('yubikey: please run this in a Terminal window of your own. The PIN is typed here, and nobody else may see it.')
def signature(public, message):
    from cryptography.exceptions import InvalidSignature
    from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat, load_pem_public_key
    from ykman.device import list_all_devices
    from yubikit.core.smartcard import SmartCardConnection
    from yubikit.piv import InvalidPinError, KEY_TYPE, PivSession, SLOT
    raw = lambda k: k.public_bytes(Encoding.Raw, PublicFormat.Raw); want = load_pem_public_key(Path(public).read_bytes()); found = list_all_devices()
    if len(found) != 1: sys.exit('yubikey: %s. Please plug in the one with Porchlight\'s key, and no other.' % ('no YubiKey is plugged in' if not found else '%d YubiKeys are plugged in' % len(found)))
    with found[0][0].open_connection(SmartCardConnection) as c:
        s = PivSession(c); m = s.get_slot_metadata(SLOT.SIGNATURE)
        if m.key_type != KEY_TYPE.ED25519 or raw(m.public_key) != raw(want): sys.exit('yubikey: this YubiKey holds another key. Nothing was signed.')
        pin = getpass.getpass('PIN of the YubiKey: ')
        try: s.verify_pin(pin)
        except InvalidPinError as e: sys.exit('yubikey: wrong PIN, %d tries left. Nothing was signed.' % e.attempts_remaining)
        print('Now touch the YubiKey.', flush=True); got = s.sign(SLOT.SIGNATURE, KEY_TYPE.ED25519, message, None)
    try: want.verify(got, message)
    except InvalidSignature: sys.exit('yubikey: the signature does not fit the public half. Nothing was written.')
    return got
if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) == 3 and a[0] == 'test':
        own_window(); m = (b'Porchlight: a test of the signature, not an update.\n' + os.urandom(SLOT_BYTES))[:SLOT_BYTES]; Path(a[2]).write_bytes(m + signature(a[1], m)); print('The signature is right. Done.')
    elif len(a) == 3 and a[0] == 'sign':
        own_window(); d = Path(a[2]); m = (d / 'head.bin').read_bytes(); magic, one, number, *_, test = struct.unpack_from('<8s5IB', m); name = m[32:48].split(b'\0')[0].decode('ascii')
        if len(m) != SLOT_BYTES or magic != b'PORCHUP1' or test: sys.exit('yubikey: %s is not the head of a release' % (d / 'head.bin'))
        print('This signs Porchlight %s, number %d, for everybody.' % (name.replace('-', ' '), number)); (d / 'head.sig').write_bytes(signature(a[1], m)); print('Signed. Done.')
    elif len(a) == 2 and a[0] == 'lines':
        from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat, load_pem_public_key
        print('{{%s}, false}' % ', '.join('0x%02x' % x for x in load_pem_public_key(Path(a[1]).read_bytes()).public_bytes(Encoding.Raw, PublicFormat.Raw)))
    else: sys.exit(__doc__)
