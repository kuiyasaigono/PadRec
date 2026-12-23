// SPDX-License-Identifier: GPL-3.0-or-later
// Compiled only into the temporary console harness. Tests never enumerate drives.
using System;
using System.IO;
internal class Tests {
    static string sandbox,dir;
    static int passed;
    static void Check(bool pass) {
        if(!pass) throw new Exception("Assertion failed: "+(passed+1));
        ++passed;
    }
    static void Fail(Action task) {
        try { task(); } catch(IOException) { ++passed; return; }
        throw new Exception("Expected denial");
    }
    static string P(string n) { return Path.Combine(dir,n); }
    static void Put(string n,string content) { File.WriteAllText(P(n),content); }
    static void Fresh() {
        sandbox=Installer.Sandbox=Path.Combine(Environment.CurrentDirectory,Guid.NewGuid().ToString("N"));
        dir=Path.Combine(sandbox,Installer.Sub);
        Directory.CreateDirectory(dir);
        Directory.CreateDirectory(Path.Combine(sandbox,@"wiiu\environments\aroma\modules"));
        Put("Screenshot.wps","unchanged"); Put("XPADLINK.wps","other");
        Put("PadLink.wps.bak","unrelated backup"); Put("PadRec.txt","user text");
    }
    static Installer.Plan Plan() { return Installer.Preview(sandbox); }
    static void Main() {
        if(!new DirectoryInfo(Environment.CurrentDirectory).Name.StartsWith("mock-"))
            throw new InvalidOperationException("Mock-only test.");
        Installer.Source=Path.Combine(Environment.CurrentDirectory,"PadRec.wps");
        // A config subfolder is not a second active plugin path. Verify
        // the exact layout of an upgrade including a preserved old copy.
        Fresh();
        Directory.CreateDirectory(P("config"));
        Put(@"config\PadLink.wps","inactive");
        Put(@"config\padlink.json","{}");
        Put("Dual U.wps","dual");
        Put("PadRec.wps","old 0.6");
        var upgrade=Plan();
        Check(upgrade.Copy && upgrade.Move.Count==1 && upgrade.Move[0]=="PadRec.wps");
        Installer.Apply(upgrade);
        Check(File.ReadAllText(Path.Combine(upgrade.Backup,"PadRec.wps"))=="old 0.6");
        Check(File.ReadAllText(P(@"config\PadLink.wps"))=="inactive" && File.ReadAllText(P(@"config\padlink.json"))=="{}");
        Check(File.ReadAllText(P("Dual U.wps"))=="dual" && Installer.Hash(P("PadRec.wps"))==Pin.Hash);
        Fresh();
        var p=Plan(); Check(p.Move.Count==0 && p.Copy);
        Installer.Apply(p); Check(!Plan().Changed && !Directory.Exists(p.Backup));
        Check(Installer.Hash(P("PadRec.wps"))==Pin.Hash);
        Put("PadLink (1).wps","link"); Put("pAdLiNk_04.WPS","link2");
        Put("PadRec_02.wps","rec"); Put("PadRec (2).wps","rec2");
        p=Plan(); Check(!p.Copy && p.Move.Count==4 && p.Describe().Contains("PadLink (1).wps"));
        Installer.Apply(p);
        Check(!Plan().Changed && Directory.GetFiles(p.Backup).Length==4);
        Check(File.ReadAllText(Path.Combine(p.Backup,"PadLink (1).wps"))=="link");
        Check(File.ReadAllText(P("Screenshot.wps"))=="unchanged" && File.ReadAllText(P("XPADLINK.wps"))=="other");
        Check(File.ReadAllText(P("PadLink.wps.bak"))=="unrelated backup" && File.ReadAllText(P("PadRec.txt"))=="user text");
        string retained=p.Backup;
        Put("PadRec.wps","old"); Put("PadLink.wps","oldlink");
        p=Plan(); Check(p.Copy && p.Move.Count==2);
        Installer.Apply(p);
        Check(File.ReadAllText(Path.Combine(p.Backup,"PadRec.wps"))=="old" && !Plan().Changed);
        Check(Directory.GetFiles(retained).Length==4);
        Fresh(); Put("PadRec.wps","old"); Put("PadLink.wps","keep");
        p=Plan(); Installer.Serial="mock-B"; Fail(delegate { Installer.Apply(p); });
        Installer.Serial="mock-A"; Put("PadLink.wps","changed");
        Fail(delegate { Installer.Apply(p); }); Check(!Directory.Exists(p.Backup));
        p=Plan(); Directory.CreateDirectory(p.Backup); File.WriteAllText(Path.Combine(p.Backup,"PadLink.wps"),"protected");
        Fail(delegate { Installer.Apply(p); }); Check(File.ReadAllText(Path.Combine(p.Backup,"PadLink.wps"))=="protected");
        p=Plan(); Installer.FailAfterMoves=1;
        Fail(delegate { Installer.Apply(p); }); Installer.FailAfterMoves=-1;
        Check(File.ReadAllText(P("PadRec.wps"))=="old" && File.ReadAllText(P("PadLink.wps"))=="changed");
        p=Plan(); Installer.FailOnInstall=true;
        Fail(delegate { Installer.Apply(p); }); Installer.FailOnInstall=false;
        Check(File.ReadAllText(P("PadRec.wps"))=="old" && File.ReadAllText(P("PadLink.wps"))=="changed");
        p=Plan(); Installer.Apply(p); Check(!Plan().Changed);
        string source=Installer.Source;
        Installer.Source=Path.Combine(sandbox,"corrupt");
        var data=File.ReadAllBytes(source); data[data.Length-1]^=1;
        File.WriteAllBytes(Installer.Source,data); Fail(delegate { Plan(); });
        Installer.Source=source;
        Fail(delegate { Installer.Preview(Path.Combine(sandbox,"other")); });
        string modules=Path.Combine(sandbox,@"wiiu\environments\aroma\modules");
        Directory.Move(modules,modules+"-mock");
        Fail(delegate { Plan(); });
        Console.WriteLine("SD installer: {0} checks passed on isolated temporary mock folders",passed);
    }
}
