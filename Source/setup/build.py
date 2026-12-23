# SPDX-License-Identifier: GPL-3.0-or-later
"""Build both binaries in a private directory. Run the mock only, never the GUI."""
from pathlib import Path
import hashlib,os,subprocess,tempfile,shutil
setup=Path(__file__).resolve().parent
plugin=setup.parent/'PadRec.wps'
csc=Path(os.environ['SystemRoot'])/'Microsoft.NET'/'Framework64'/'v4.0.30319'/'csc.exe'
raw=plugin.read_bytes()
assert raw[:11]==b'\x7fELF\x01\x02\x01\xca\xfePL'
digest=hashlib.sha256(raw).hexdigest().upper()
with tempfile.TemporaryDirectory(dir=str(setup),prefix='mock-') as tmp:
    root=Path(tmp)
    pin=root/'Pin.cs'
    pin.write_text('internal static class Pin { internal const string Hash="'+digest+'"; internal const long Length='+str(len(raw))+'L; }')
    env=dict(os.environ,TEMP=str(root),TMP=str(root))
    def build(name,main,arg):
        out=root/name
        subprocess.run([str(csc),'/nologo','/codepage:65001','/optimize+','/platform:anycpu','/warnaserror+',
            '/reference:System.Windows.Forms.dll','/reference:System.Drawing.dll','/out:'+str(out),*arg,
            str(setup/'PadRecSD.cs'),str(setup/main),str(pin)],cwd=root,check=True,env=env)
        return out
    gui=build('PadRecSD.exe','Window.cs',['/target:winexe'])
    test=build('Check.exe','Tests.cs',['/target:exe','/define:TESTING'])
    shutil.copyfile(plugin,root/'PadRec.wps')
    subprocess.run([str(test)],cwd=root,env=env,check=True)
    assert digest==hashlib.sha256(plugin.read_bytes()).hexdigest().upper()
    shutil.copyfile(gui,setup/'PadRecSD.exe')
    print('Setup SHA256 pin:',digest)

