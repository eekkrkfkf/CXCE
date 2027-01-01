"""Host replay checks for the CXCE 0.2 image. All writes go to a fresh temporary directory."""
import hashlib
import os
from pathlib import Path
from shutil import copyfile
import subprocess
import sys
import tempfile

root = Path(sys.argv[1]).resolve()
vm = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else Path(__file__).resolve().parent / 'vm'
menu = '87051e6ef263d0d43145a864d7a70ae5b05da49c90e29b5e5b457e60dadb23f9'
explorer = '0e9cda05b53da60b98fc4fb83c5d66c446db6dce8ec7295e8316aca08fc2c906'
after = '89828219e14cee644b09a05d086c74dd29b21434441d98706c164ca578ebc9c2'
battery75 = '3f74d82dcc328935a553c944398478eaddc1ed74a381043d89b12e6b7220bf4c'
on_usb = '366c84a522bfe52e52e9aea2069da607e7da49452c857d8e348d5b8a85c6da2a'
unplugged = 'a558b7db8f7bab34d7bb9c53cefc2c7a1c6ef0dcb7ad49f55d75162429988ad1'


def check(*args, error=None, expected=None, log=(), level=25, rtc=1798288997,
          otg='0x300000', save=False, resume=False):
    env = {k:v for k,v in os.environ.items() if not k.startswith('VM_')}
    env.update(VM_LEVEL=str(level), VM_RTC=str(rtc), VM_OTG=str(otg))
    if save:
        env['VM_SAVE'] = '1'
    if resume:
        env['VM_RESUME'] = '1'
    proc = subprocess.run([str(vm), *map(str,args)], cwd=tmp, capture_output=True, timeout=120, env=env)
    out = proc.stderr.decode()
    print(*args, out.strip(), flush=True)
    if error:
        assert proc.returncode == 1 and error in out
        return
    assert proc.returncode == 0 and all(s in out for s in log)
    if expected:
        raw = (tmp/'screen.rgb565').read_bytes()
        digest = hashlib.sha256(raw).hexdigest()
        assert len(raw) == 153600 and digest == expected, (digest,expected)


with tempfile.TemporaryDirectory() as d:
    tmp = Path(d)
    slot_a = tmp/'ResumeA.tns'
    slot_b = tmp/'ResumeB.tns'
    assert (root/'WinCE.tns').is_file()
    check('verify', error='missing or truncated')
    copyfile(root/'State.tns',tmp/'State.tns')
    check('verify', error='Missing Data')
    for i in range(7):
        name = 'Data%d.tns'%i
        copyfile(root/name,tmp/name)
    check('verify')
    print('** Menu and A/B save recovery **')
    check('tap', save=True, expected=menu, log=('slot=0 sequence=1','status=00/02/19','io=59 '))
    check('replay',0, resume=True, expected=menu)
    backup = slot_a.read_bytes()
    check('tap',188,174, resume=True, save=True, log=('slot=1 sequence=2',))
    assert backup == slot_a.read_bytes()
    with slot_b.open('r+b') as f:
        f.truncate(slot_b.stat().st_size-128)
    check('replay',0, resume=True, expected=menu, log=('slot=0 sequence=1 fallback=1',))
    check('replay',0, resume=True, save=True, expected=menu, log=('slot=1 sequence=2',))
    with slot_b.open('r+b') as f:
        f.seek(93000)
        b = f.read(1)
        f.seek(93000)
        f.write(bytes([b[0]^1]))
    check('replay',0, resume=True, expected=menu, log=('fallback=1',))
    slot_a.write_bytes(backup[:37])
    check('replay',0, resume=True, error='Save damaged')
    slot_a.unlink()
    slot_b.unlink()
    print('** Open My Device, create a folder, close Explorer, terminate, reload and reopen **')
    check('double',38,84, save=True, expected=explorer, log=('io=98 ',))
    for x,y in [(28,8),(56,50),(286,170),(308,10)]:
        check('tap',x,y, resume=True, save=True)
    check('double',38,84, resume=True, save=True, expected=after, log=('sequence=6',))
    slot_a.unlink()
    slot_b.unlink()
    print('** Battery, USB insertion and removal. Clock changes from 20:43 to 20:44 to 20:59 **')
    check('replay',2000,level=-1,log=('status=00/ff/ff',))
    check('replay',1700,level=75,save=True,expected=battery75,log=('status=00/01/4b',))
    check('replay',6300,level=75,rtc=1798289062,otg='0x320000',resume=True,save=True,log=('status=01/01/4b',))
    check('replay',24500,level=75,rtc=1798289062,otg='0x320000',resume=True,save=True,expected=on_usb)
    check('replay',32000,level=50,rtc=1798289950,otg='0x310000',resume=True,save=True,
          expected=unplugged,log=('status=00/02/32',))
    print('** Damaged base image **')
    with (tmp/'Data0.tns').open('r+b') as f:
        f.write(bytes(8))
    check('verify',error='Bad page')
    with (tmp/'State.tns').open('r+b') as f:
        f.seek(24)
        f.write(bytes([255])*4)
    check('verify',error='checksum')
    print('PASS')
