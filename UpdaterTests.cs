using System;
using System.IO;
using System.IO.Compression;
using System.Security.Cryptography;

class UpdaterTests {
    static void Check(bool ok) { if(!ok) throw new Exception("Updater test failed"); }
    static void Reject(Action test) {
        try { test(); } catch(InvalidDataException) { return; }
        throw new Exception("Invalid update accepted");
    }
    static void Unpack(string dest,string extra,bool corrupt) {
        using(var data=new MemoryStream()) {
            using(var zip=new ZipArchive(data,ZipArchiveMode.Create,true)) {
                foreach(var name in Updater.Files())
                    using(var file=zip.CreateEntry(name).Open()) file.WriteByte(42);
                if(extra!=null) using(var file=zip.CreateEntry(extra).Open()) file.WriteByte(1);
            }
            using(var sha=SHA256.Create()) {
                string hash=BitConverter.ToString(sha.ComputeHash(data.ToArray())).Replace("-","").ToLowerInvariant();
                Updater.Extract(data,new Updater.Asset {size=(int)data.Length,digest=corrupt?"bad":"sha256:"+hash},dest);
            }
        }
    }
    static int Main(string[] args) {
        if(args.Length==1 && args[0]=="--self") {
            var install=AppDomain.CurrentDomain.BaseDirectory;
            var stageDir=Directory.CreateDirectory(Path.Combine(install,"stage")).FullName;
            Unpack(stageDir,null,false);
            Updater.Apply(install,stageDir);
            return 0;
        }
        Check(Updater.VersionCode("v0.1.0")==1000 && Updater.VersionCode("v1.10.1")==1010001);
        Reject(()=>Updater.VersionCode("v1.1.0-beta"));
        var root=Directory.CreateDirectory(Path.Combine(Path.GetTempPath(),"MS Saga "+Guid.NewGuid())).FullName;
        try {
            Func<string,string> dir=name=>Directory.CreateDirectory(Path.Combine(root,name)).FullName;
            Reject(()=>Unpack(dir("bad"),null,true));
            Reject(()=>Unpack(dir("traversal"),"../bad.exe",false));
            Reject(()=>Unpack(dir("duplicate"),"MSSagaPC.exe",false));
            var copy=Path.Combine(dir("running"),"MSSagaUpdate.exe");
            File.Copy(typeof(UpdaterTests).Assembly.Location,copy);
            using(var child=System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(copy,"--self") { UseShellExecute=false })) {
                child.WaitForExit();
                Check(child.ExitCode==0 && File.ReadAllBytes(copy)[0]==42);
            }
            var user=new[]{Path.Combine(dir("mods"),"test"),Path.Combine(dir("disc_extracted"),"SLUS_212.70"),Path.Combine(root,"save")};
            foreach(var path in user) File.WriteAllText(path,"keep");
            foreach(var name in Updater.Files()) File.WriteAllText(Path.Combine(root,name),"old");
            using(File.Open(Path.Combine(root,"SDL3.dll"),FileMode.Open,FileAccess.Read,FileShare.None)) {
                var stage=dir("locked");
                Unpack(stage,null,false);
                try { Updater.Apply(root,stage); throw new Exception("Expected lock failure"); } catch(IOException) {}
            }
            foreach(var name in Updater.Files()) Check(File.ReadAllText(Path.Combine(root,name))=="old");
            var next=dir("next");
            Unpack(next,null,false);
            Updater.Apply(root,next);
            foreach(var name in Updater.Files()) Check(File.ReadAllBytes(Path.Combine(root,name))[0]==42);
            foreach(var path in user) Check(File.ReadAllText(path)=="keep");
            Console.WriteLine("PASS version, digest, traversal, duplicates, rollback and user files");
        } finally { Directory.Delete(root,true); }
        return 0;
    }
}
