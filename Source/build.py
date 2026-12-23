# SPDX-License-Identifier: GPL-3.0-or-later
"""Run with python build.py. Set DEVKITPRO, or WUT_ROOT, and put tools on PATH."""
import os, pathlib, subprocess, shutil,struct,zlib
P=pathlib.Path
os.chdir(P(__file__).resolve().parent)
dk=P(os.environ.get('DEVKITPRO','/opt/devkitpro'))
wut=P(os.environ.get('WUT_ROOT',dk/'wut'))
cc=shutil.which('powerpc-eabi-gcc') or str(dk/'devkitPPC/bin/powerpc-eabi-gcc')
conv=shutil.which('elf2rpl') or str(dk/'tools/bin/elf2rpl')
def run(*args): subprocess.run(args,check=True)
ld=(wut/'share/wut.ld').read_text()
assert '   . = ORIGIN(loadmem);' in ld
ld=ld.replace('   . = ORIGIN(loadmem);','''
   .wups.meta ALIGN(4) : { KEEP(*(.wups.meta)) } > datamem
   .wups.load ALIGN(4) : { KEEP(*(.wups.load)) } > datamem
   .wups.hooks ALIGN(4) : { KEEP(*(.wups.hooks)) } > datamem
   . = ORIGIN(loadmem);''').replace('   /DISCARD/ : {','''
   .fimport_homebrew_memorymapping ALIGN(16) : { KEEP(*(.fimport_homebrew_memorymapping)) } > loadmem
   .dimport_homebrew_memorymapping ALIGN(16) : { KEEP(*(.dimport_homebrew_memorymapping)) } > loadmem
   /DISCARD/ : {''')
P('plugin.ld').write_text(ld)
arch='-DESPRESSO -mcpu=750 -meabi -mhard-float -msdata=none'.split()
flags='-std=gnu11 -O2 -ffreestanding -fno-builtin -fno-strict-aliasing -fno-tree-loop-distribute-patterns -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables -fno-unwind-tables -Wall -Wextra -Werror -D__WIIU__ -D__WUT__'.split()
files='main video audio sd avi jpeg'.split()
run(cc,*arch,*flags,'-I'+str(wut/'include'),'-c',*[f+'.c' for f in files])
run(cc,*arch,'-c','mapped.S')
run(cc,*arch,'-nostdlib','-Tplugin.ld','-Wl,--emit-relocs,--gc-sections,--no-eh-frame-hdr,-e,__wups_start,-Map,PadRec.map',
    '-o','PadRec.elf',*[f+'.o' for f in files],'mapped.o','-L'+str(wut/'lib'),'-lwut','-lgcc')
run(conv,'PadRec.elf','PadRec.rpx')
b=bytearray(P('PadRec.rpx').read_bytes())
assert b[:9]==b'\x7fELF\1\2\1\xca\xfe' and b[16:20]==b'\xfe\1\0\x14'
b[9:11]=b'PL'
P('PadRec.wps').write_bytes(b)
print('PadRec.wps',len(b),'bytes')

