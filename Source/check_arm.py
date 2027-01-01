"""Run the uncompressed Zehn code at main on an ARM926 with simulated Ndless OS calls.
Requirements: pip install unicorn pyelftools. Use the matching release ELF for symbols.
No calculator ROM, TI loader, live OS, LCD timing or physical keypad is tested.
"""
import struct, sys
from pathlib import Path
import unicorn as uc
from unicorn.arm_const import *
from elftools.elf.elffile import ELFFile
import tempfile, hashlib
save_dir=tempfile.TemporaryDirectory()
out=Path(save_dir.name)
power='--power' in sys.argv
pstate=0
calibrate='--clock' in sys.argv
failed='--write-fail' in sys.argv
manual='--manual' in sys.argv
resume='--resume' in sys.argv
if resume:
    (out/'ResumeA.tns').write_bytes(Path('arm-saved.bin').read_bytes())
base=0x100000
root=Path(sys.argv[1])
explore="--explore" in sys.argv
touch="--touch" in sys.argv
fault=next((m for m in ['--missing','--short','--low-memory'] if m in sys.argv),None)
assert sum(map(bool,(explore,touch,fault)))<=1
expected={'--missing':'Missing Data', '--short':'truncated', '--low-memory':'Not enough'}
messages=[]
with open("WinCE.elf","rb") as f:
    syms={s.name:base+s['st_value'] for s in ELFFile(f).get_section_by_name('.symtab').iter_symbols() if s['st_value']}
data=(root/'WinCE.tns').read_bytes()
data=data[data.rindex(b'Zehn'):]
_,version,size,nr,nf,extra,alloc,entry=struct.unpack_from('<8I',data)
assert size==len(data) and version==1
code=bytearray(data[32+(nr+nf)*4+extra:])
for i in range(nr):
    loc=struct.unpack_from('<I',data,32+4*i)[0]
    kind,pos=loc&255,loc>>8
    assert kind in (0,1,2,4)
    while kind!=4:
        val=struct.unpack_from('<I',code,pos)[0]
        if kind==1 and val==0xffffffff: break
        struct.pack_into('<I',code,pos,0 if kind==2 else val+base)
        if kind!=1: break
        pos+=4
u=uc.Uc(uc.UC_ARCH_ARM,uc.UC_MODE_ARM)
u.ctl_set_cpu_model(UC_CPU_ARM_926)
u.mem_map(base,0x4000000)
u.mem_write(base,bytes(code))
assert alloc<0x101000
for address in [0x90090000,0xb0000000,0xc0000000]:
    u.mem_map(address,4096)
def poke(addr,value):
    u.mem_write(addr,struct.pack('<I',value))
poke(0x90090000,604800 if calibrate else 1798288997)
poke(0xb0000080,0x300000)
poke(0xc0000010,0x11000000)
u.mem_map(0x11000000,0x26000)
# Synthetic upright TI-OS battery indicator with three filled rows.
for x1 in range(305,315):
    for y1 in range(4,19):
        color=0xffff if x1 in (305,314) or y1 in (4,18) else 0xff00 if y1>14 else 0x4208
        u.mem_write(0x11000000+2*(240*x1+y1),struct.pack('<H',color))
end=0x201000
argv=0x210000
u.mem_write(argv,struct.pack('<I',argv+8)+b'\0'*4+b'/documents/CXCE/WinCE.tns\0')
u.reg_write(UC_ARM_REG_SP,0x4000000)
u.reg_write(UC_ARM_REG_LR,end)
u.reg_write(UC_ARM_REG_R0,1)
u.reg_write(UC_ARM_REG_R1,argv)
def number(addr):
    return struct.unpack('<I',u.mem_read(addr,4))[0]
def cstr(addr):
    return bytes(u.mem_read(addr,128)).split(b'\0')[0].decode()
regs=[UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3]
calls='enable_relative_paths nl_hwsubtype lcd_type nuc_fopen nuc_fread nuc_fwrite nuc_fseek nuc_fclose _show_msgbox malloc free calloc lcd_init lcd_blit wait_no_key_pressed touchpad_getinfo touchpad_scan isKeyPressed msleep'.split()
for i,name in enumerate(calls):
    u.mem_write(syms[name],struct.pack('<II',0xef000000+i,0xe12fff1e))
heap=0x300000
files={}
frames=0
poll=0
key_step=-1
keys="20261226204317"
ending=False
manual_done=False
save_failed=False
resume_checked=False
pools={}
live={}
peak=0
def service(u,intno,_):
    global heap,frames,peak,poll,key_step,ending,manual_done,save_failed,resume_checked,pstate
    pc=u.reg_read(UC_ARM_REG_PC)
    cmd=number(pc-4)&0xffff
    assert cmd<len(calls) and pc==syms[calls[cmd]]+4, (hex(pc),hex(number(pc-4)))
    fn=calls[cmd].removeprefix('nuc_')
    a,b,c,d=[u.reg_read(r) for r in regs]
    v=0
    if fn in ['malloc','calloc']:
        n=((a*b if fn=='calloc' else a)+7)&~7
        if fault=='--low-memory' and frames>=1 and n==8192:
            u.reg_write(UC_ARM_REG_R0,0)
            return
        if pools.get(n):v=pools[n].pop()
        else:v=heap;heap+=n
        assert heap<0x3f00000
        live[v]=n
        peak=max(peak,sum(live.values()))
        if fn=='calloc':u.mem_write(v,b'\0'*n)
    elif fn=='free' and a:pools.setdefault(live.pop(a),[]).append(a)
    elif fn in ('nl_hwsubtype','lcd_type'):v=2
    elif fn=='fopen':
        name=cstr(a)
        mode=cstr(b)
        if name in ['ResumeA.tns','ResumeB.tns','ClockRef.tns']:
            dest=out/name
            assert mode in ('rb','wb')
        else:
            assert name in ['State.tns']+['Data%d.tns'%i for i in range(9)]
            assert mode=='rb'
            dest=root/name
        if not (fault=='--missing' and name=='Data5.tns') and (mode=='wb' or dest.exists()):
            v=max(files,default=100)+1
            files[v]=open(dest,mode)
    elif fn=='fwrite':
        if failed:
            v=files[d].write(bytes(u.mem_read(a,min(b*c,101))))//b
            save_failed=True
        else:
            v=files[d].write(bytes(u.mem_read(a,b*c)))//b
    elif fn=='fread':
        dat=files[d].read(b*c)
        if fault=='--short': dat=dat[:-1]
        u.mem_write(a,dat);v=len(dat)//b
    elif fn=='fseek':files[a].seek(b,c)
    elif fn=='fclose':files.pop(a).close()
    elif fn=='touchpad_getinfo' and touch:
        v=0x220000
        u.mem_write(v,struct.pack('<HH',1260,960))
    elif fn=='touchpad_scan' and touch:
        # Simulated motion from (158,112) to (22,227), followed by a pad click.
        tx,ty=(900,700) if poll==1 else (492,355)
        u.mem_write(a,struct.pack('<BBHHBBHBB',int(poll<=4),1,tx,ty,0,0,0,int(poll==3),0))
    elif fn=='lcd_init':
        assert a in (0,0xffffffff)
        v=1
    elif fn=='lcd_blit':
        assert b==0
        frames+=1
        if frames==1:
            Path('arm-desktop.raw').write_bytes(u.mem_read(a,153600))
            assert number(syms['level'])==25
        if key_step==17:
            Path("arm-status.raw").write_bytes(u.mem_read(a,153600))
        if touch and poll==2:
            assert (number(syms['mouse_x']),number(syms['mouse_y']))==(22,227)
            print("Simulated touchpad reached Start at (22,227)")
    elif fn=='wait_no_key_pressed' and resume and frames==1 and not resume_checked:
        resume_checked=True
        assert number(syms['serial'])==1
        assert bytes(u.mem_read(syms['screen'],153600))==Path("arm-start.raw").read_bytes()
        print("ARM save reopened with identical framebuffer")
    elif fn=='wait_no_key_pressed' and calibrate and frames>0:
        key_step+=1
    elif fn=='_show_msgbox':
        if not fault:raise RuntimeError(cstr(b))
        messages.append(cstr(b))
    elif fn=='isKeyPressed':
        if calibrate and key_step<=17:
            name='T' if key_step==0 else keys[key_step-1] if 1<=key_step<=14 else ('ENTER','1','ESC')[key_step-15]
            v=int(a==syms['KEY_NSPIRE_'+name])
        elif save_failed:
            v=int(a in [syms['KEY_NSPIRE_ESC'],syms['KEY_NSPIRE_CTRL'],syms['KEY_NSPIRE_ENTER']])
        else:
            if a==syms['KEY_NSPIRE_ESC']:
                poll+=1
                t=number(syms['ticks'])
                if poll%400==0:print('poll',poll,'ticks',t,'frames',frames,flush=True)
                if poll>8000:raise RuntimeError('unresponsive')
                if power and pstate<3 and t>=[85400,91700,97900][pstate]:
                    # The CE driver's cached SYSTEM_POWER_STATUS_EX2, inside emulated SDRAM.
                    target=0x3e03128
                    ptr=number(syms['page']+4*(target//8192))
                    assert ptr
                    record=bytes(u.mem_read(ptr+target%8192,3))
                    print('ticks',t,'guest AC / flags / percent',record.hex(),flush=True)
                    assert record==bytes([int(pstate==1),2,25])
                    Path('arm-power%d.raw'%pstate).write_bytes(u.mem_read(syms['screen'],153600))
                    poke(0xb0000080,0x320000 if pstate==0 else 0x310000)
                    poke(0x90090000,1798289062+65*pstate)
                    pstate+=1
                if resume or failed or t>=(101700 if explore else 97900 if power else 86100):
                    ending=True
                    if not resume and not power:
                        Path('arm-explorer.raw' if explore else 'arm-start.raw').write_bytes(u.mem_read(syms['screen'],153600))
                    if not manual or manual_done:v=1
            if ending and a==syms['KEY_NSPIRE_S'] and manual:
                v=1;manual_done=True
            if ending and a==syms['KEY_NSPIRE_CTRL'] and (resume or manual_done):v=1
            if explore:
                if a==syms['KEY_NSPIRE_4'] and 1<=poll<=30:v=1
                if a==syms['KEY_NSPIRE_8'] and 1<=poll<=7:v=1
                if a==syms['KEY_NSPIRE_9'] and poll==32:v=1
            elif not touch and not power and a==syms['KEY_NSPIRE_0'] and poll==2:v=1
    u.reg_write(UC_ARM_REG_R0,v)
u.hook_add(uc.UC_HOOK_INTR,service)
try:
    u.emu_start(syms['main'],end,timeout=550000000)
finally:
    print('PC=%08x LR=%08x'%(u.reg_read(UC_ARM_REG_PC),u.reg_read(UC_ARM_REG_LR)), 'peak',peak, 'live',len(live))
assert u.reg_read(UC_ARM_REG_PC)==end and not files and not live
if fault:
    assert len(messages)==1 and expected[fault] in messages[0] and u.reg_read(UC_ARM_REG_R0)==1
    print(fault,'PASS',messages[0])
    sys.exit(0)
assert u.reg_read(UC_ARM_REG_R0)==0
if failed:
    assert save_failed and (out/'ResumeA.tns').stat().st_size==101
    print('PASS: failed write, returned to CE, explicit Ctrl Esc')
    sys.exit(0)
if calibrate:
    assert number(syms['anchored'])==1 and (out/'ClockRef.tns').stat().st_size==16
    print('PASS: manual RTC calibration')
assert number(syms['serial'])==1
saved=(out/'ResumeA.tns').read_bytes()
assert saved[-12:-8]==b'DONE' and not (out/'ResumeB.tns').exists()
print('verified',len(saved),'bytes, frames',frames,'polls',poll)
if power:
    assert pstate==3
    print("PASS: CX II MMIO -> ARM Zehn -> CE driver -> battery / USB / battery")
    sys.exit(0)
if not resume:
    Path('arm-saved.bin').write_bytes(saved)
    assert frames>=3
    file='arm-explorer.raw' if explore else 'arm-start.raw'
    actual=hashlib.sha256(Path(file).read_bytes()).hexdigest()
    print(file,actual)
    assert actual==('0e9cda05b53da60b98fc4fb83c5d66c446db6dce8ec7295e8316aca08fc2c906' if explore else '87051e6ef263d0d43145a864d7a70ae5b05da49c90e29b5e5b457e60dadb23f9')
    print("PASS: ARM framebuffer matches Linux host")
