// SPDX-License-Identifier: GPL-3.0-or-later
// Windows .NET Framework 4.x. The release build has no mock or command-line path.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Windows.Forms;

internal static class Installer {
    internal const string Sub = @"wiiu\environments\aroma\plugins";
    internal const string FileName = "PadRec.wps";
    internal const string Archive = @"wiiu\PadRec_Backup";
    internal static readonly StringComparer Ignore = StringComparer.OrdinalIgnoreCase;
    internal static string Hash(string path) {
        using (var f = new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.Read))
        using (var sha = SHA256.Create())
            return BitConverter.ToString(sha.ComputeHash(f)).Replace("-","");
    }
    internal static bool Candidate(string name) {
        return (name.StartsWith("PadLink",StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("PadRec",StringComparison.OrdinalIgnoreCase)) &&
                name.EndsWith(".wps",StringComparison.OrdinalIgnoreCase);
    }
    static void Require(bool ok,string message) { if (!ok) throw new IOException(message); }
    static void CheckPath(string path,bool directory) {
        string p=Path.GetFullPath(path);
        Require(!p.StartsWith(@"\\",StringComparison.Ordinal),"ネットワークパスは使用できません。");
        while(p!=null) {
            FileAttributes a=File.GetAttributes(p);
            Require((a & FileAttributes.ReparsePoint)==0,"リンクを含むパスは使えません。\r\n"+p);
            Require(((a & FileAttributes.Directory)!=0)==directory,"ファイルまたはフォルダーの種類が違います。\r\n"+p);
            DirectoryInfo parent=Directory.GetParent(p);
            p=parent==null ? null : parent.FullName;
            directory=true;
        }
    }
    static bool Exists(string path) {
        try { File.GetAttributes(path); return true; }
        catch(FileNotFoundException) { return false; }
        catch(DirectoryNotFoundException) { return false; }
    }
    static void CheckSource(string path) {
        CheckPath(path,false);
        Require(new FileInfo(path).Length==Pin.Length && Hash(path)==Pin.Hash,
            "同梱の PadRec.wps が壊れているか、別の版です。ZIPをPC上でもう一度展開してください。");
    }

#if TESTING
    internal static string Sandbox;
    internal static string Source;
    internal static string Serial="mock-A";
    internal static int FailAfterMoves=-1;
    internal static bool FailOnInstall;
    static string Identity(string root) {
        Require(Ignore.Equals(Path.GetFullPath(root),Sandbox),"Only the test folder is allowed.");
        return Serial;
    }
#else
    internal static readonly string Source=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,Sub,FileName);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
    static extern bool GetVolumeInformation(string root, StringBuilder label, uint labelSize,
        out uint serial,out uint maxName,out uint flags,StringBuilder fs,uint fsSize);
    static string Identity(string root) {
        Require(root!=null && root.Length==3 && root[1]==':' && root[2]=='\\' &&
                Ignore.Equals(Path.GetPathRoot(root),root) &&
                !Ignore.Equals(root,Path.GetPathRoot(Environment.SystemDirectory)) &&
                !Ignore.Equals(root,Path.GetPathRoot(Source)),
                "PCに展開したフォルダーから実行し、別のSDカードを選んでください。");
        DriveInfo drive=new DriveInfo(root);
        Require((drive.DriveType==DriveType.Removable || drive.DriveType==DriveType.Fixed) &&
                drive.IsReady && Ignore.Equals(drive.DriveFormat,"FAT32"),
                "FAT32形式のWii U用SDカードを選んでください。");
        uint serial,maxName,flags;
        var label=new StringBuilder(261); var fs=new StringBuilder(32);
        Require(GetVolumeInformation(root,label,261,out serial,out maxName,out flags,fs,32),
            "SDカードを読み取れません。");
        return label.ToString()+"  ["+serial.ToString("X8")+"]";
    }
    internal static List<string> Drives() {
        var result=new List<string>();
        foreach(var drive in DriveInfo.GetDrives()) {
            try { Identity(drive.Name); CheckRoot(drive.Name); result.Add(drive.Name); }
            catch (Exception) { /* A card may have been removed during enumeration. */ }
        }
        return result;
    }
#endif
    static void CheckRoot(string root) {
        CheckPath(Path.Combine(root,Sub),true);
        CheckPath(Path.Combine(root,@"wiiu\environments\aroma\modules"),true);
        string parent=Path.Combine(root,Archive);
        if (Exists(parent)) CheckPath(parent,true);
    }
    internal sealed class Plan {
        internal string Root,Volume,Backup;
        internal readonly SortedDictionary<string,string> Snapshot=new SortedDictionary<string,string>(StringComparer.Ordinal);
        internal readonly List<string> Move=new List<string>();
        internal bool Copy=true;
        internal bool Changed { get { return Move.Count>0 || Copy; } }
        internal string Describe() {
            var s=new StringBuilder();
            s.AppendLine("SDカード   "+Root+"   "+Volume);
            s.AppendLine("対象   "+Path.Combine(Root,Sub));
            s.AppendLine();
            if(!Changed) return s.AppendLine("導入済みです。変更はありません。").ToString();
            if(Move.Count>0) {
                s.AppendLine("退避するファイル（元に戻せます）");
                foreach(string file in Move) s.AppendLine("   "+file);
                s.AppendLine("退避先   "+Backup);
                s.AppendLine();
            }
            s.AppendLine(Copy ? "追加するファイル   "+FileName : "現在の PadRec.wps はそのまま使います。");
            s.AppendLine("ほかのプラグインや録画は変更しません。");
            return s.ToString();
        }
    }
    internal static Plan Preview(string root) {
        CheckSource(Source);
        var p=new Plan();
        p.Root=root; p.Volume=Identity(root);
        CheckRoot(root);
        p.Backup=Path.Combine(root,Archive,DateTime.Now.ToString("yyyyMMdd-HHmmss")+"-"+Guid.NewGuid().ToString("N").Substring(0,10));
        string folder=Path.Combine(root,Sub);
        foreach(string full in Directory.GetFiles(folder)) {
            string name=Path.GetFileName(full);
            if(!Candidate(name)) continue;
            CheckPath(full,false);
            p.Snapshot.Add(name,Hash(full));
        }
        foreach(var kv in p.Snapshot) {
            if(kv.Key==FileName && kv.Value==Pin.Hash) p.Copy=false;
            else p.Move.Add(kv.Key);
        }
        Require(Identity(root)==p.Volume,"カードが変わりました。もう一度選び直してください。");
        return p;
    }
    static void Guard(Plan p) {
        Require(Identity(p.Root)==p.Volume,"SDカードが変わりました。");
        CheckRoot(p.Root);
        if(Exists(p.Backup)) CheckPath(p.Backup,true);
    }
    static void VerifyFile(string file,string expected) {
        CheckPath(file,false);
        Require(Hash(file)==expected,"ファイルの内容が変わりました。\r\n"+file);
    }
    static void SafeMove(string from,string to,string expected) {
        VerifyFile(from,expected);
        CheckPath(Path.GetDirectoryName(to),true);
        Require(!Exists(to),"移動先に同名のファイルがあります。\r\n"+to);
        File.Move(from,to); // Same volume, never replace an existing file.
    }
    internal static void Apply(Plan shown) {
        var now=Preview(shown.Root);
        const string changed="一覧が変わりました。再読み込みして確認してください。";
        Require(now.Volume==shown.Volume && now.Snapshot.Count==shown.Snapshot.Count,changed);
        foreach(var item in shown.Snapshot)
            Require(now.Snapshot.ContainsKey(item.Key) && now.Snapshot[item.Key]==item.Value,changed);
        if(!now.Changed) return;
        var p=now; p.Backup=shown.Backup;
        string folder=Path.Combine(p.Root,Sub);
        string target=Path.Combine(folder,FileName);
        var moved=new List<string>();
        string temp=Path.Combine(folder,"PadRec-"+Guid.NewGuid().ToString("N")+".pending");
        bool installed=false;
        try {
            Guard(p);
            if(p.Copy) {
                using(var src=new FileStream(Source,FileMode.Open,FileAccess.Read,FileShare.Read))
                using(var dst=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None)) {
                    src.CopyTo(dst); dst.Flush(true);
                }
                VerifyFile(temp,Pin.Hash);
            }
            if(p.Move.Count>0) {
                Guard(p);
                Require(!Exists(p.Backup),"退避先がすでにあります。再読み込みしてください。");
                Directory.CreateDirectory(p.Backup);
                CheckPath(p.Backup,true);
            }
            foreach(var name in p.Move) {
                Guard(p);
                string previous=Path.Combine(folder,name);
                string retained=Path.Combine(p.Backup,name);
                SafeMove(previous,retained,p.Snapshot[name]);
                moved.Add(name);
                VerifyFile(retained,p.Snapshot[name]);
#if TESTING
                if(moved.Count==FailAfterMoves) throw new IOException("Simulated interruption");
#endif
            }
            if(p.Copy) {
                Guard(p); SafeMove(temp,target,Pin.Hash); installed=true;
            }
#if TESTING
            if(FailOnInstall) throw new IOException("Simulated readback error");
#endif
            Guard(p); VerifyFile(target,Pin.Hash);
            var final=Preview(p.Root);
            Require(final.Volume==p.Volume && !final.Changed,"最終確認で差異を検出しました。");
        } catch(Exception error) {
            var failures=new List<string>();
            if(installed) {
                try { Guard(p); SafeMove(target,temp,Pin.Hash); }
                catch(Exception e) { failures.Add(e.Message); }
            }
            for(int i=moved.Count-1;i>=0;--i) {
                string name=moved[i];
                try {
                    Guard(p);
                    SafeMove(Path.Combine(p.Backup,name),Path.Combine(folder,name),p.Snapshot[name]);
                    VerifyFile(Path.Combine(folder,name),p.Snapshot[name]);
                } catch(Exception e) { failures.Add(e.Message); }
            }
            string result=failures.Count==0 ? "既存のプラグインは変更前の状態です。" :
                "自動復元が完了していません。起動前に退避先を確認してください。\r\n"+p.Backup+"\r\n"+String.Join("\r\n",failures.ToArray());
            throw new IOException(error.Message+"\r\n"+result+
                "\r\n書き込み途中の .pending ファイルが残ることがあります。Aromaは読み込みません。",error);
        }
    }
}

