using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Reflection;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Forms;

class Updater {
    const string Project = "Spamroach/MSSagaNative";
    const string Package = "MSSagaNative-Windows-x64.zip";
    const int Limit = 256 * 1024 * 1024;
    public class Asset {
        public string name {get;set;}
        public string digest {get;set;}
        public int size {get;set;}
    }
    public class Release {
        public string tag_name {get;set;}
        public bool draft {get;set;}
        public bool prerelease {get;set;}
        public Asset[] assets {get;set;}
    }

    internal static int VersionCode(string tag) {
        var m=Regex.Match(tag,@"\Av(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]{0,2})\z");
        if(!m.Success) throw new InvalidDataException("Unsupported version.");
        return int.Parse(m.Groups[1].Value)*1000000+int.Parse(m.Groups[2].Value)*1000+int.Parse(m.Groups[3].Value);
    }
    static void Fetch(string url, Stream output, int max) {
        var uri=new Uri(url);
        for(int i=0;i<5;i++) {
            if(uri.Scheme!="https" || !(uri.Host=="api.github.com" || uri.Host=="github.com" ||
                uri.Host.EndsWith(".githubusercontent.com",StringComparison.OrdinalIgnoreCase)))
                throw new InvalidDataException("Unexpected download location.");
            var req=(HttpWebRequest)WebRequest.Create(uri);
            req.UserAgent="MSSagaNative-Updater";
            req.AllowAutoRedirect=false;
            req.Timeout=req.ReadWriteTimeout=15000;
            using(var response=(HttpWebResponse)req.GetResponse()) {
                if((int)response.StatusCode>=300 && (int)response.StatusCode<400) {
                    uri=new Uri(uri,response.Headers["Location"]);
                    continue;
                }
                if(response.StatusCode!=HttpStatusCode.OK) throw new IOException("Download failed.");
                using(var stream=response.GetResponseStream()) {
                    byte[] buf=new byte[65536];
                    int n;
                    while((n=stream.Read(buf,0,buf.Length))!=0) {
                        if(output.Length+n>max) throw new InvalidDataException("Download exceeds expected size.");
                        output.Write(buf,0,n);
                    }
                }
                return;
            }
        }
        throw new IOException("Too many redirects.");
    }
    static Release Latest() {
        using(var data=new MemoryStream()) {
            Fetch("https://api.github.com/repos/"+Project+"/releases/latest",data,1024*1024);
            data.Position=0;
            var r=new JavaScriptSerializer().Deserialize<Release>(new StreamReader(data).ReadToEnd());
            if(r.draft || r.prerelease) throw new InvalidDataException("No stable version available.");
            return r;
        }
    }
    static Asset Find(Release r) {
        foreach(var a in r.assets)
            if(a.name==Package && a.size>0 && a.size<=Limit && Regex.IsMatch(a.digest??"",@"\Asha256:[a-f0-9]{64}\z")) return a;
        throw new InvalidDataException("No verified Windows package available.");
    }
    internal static string[] Files() {
        using(var reader=new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream("files")))
            return reader.ReadToEnd().Split(new[]{'\r','\n'},StringSplitOptions.RemoveEmptyEntries);
    }
    internal static void Extract(Stream data,Asset asset,string stage) {
        data.Position=0;
        using(var sha=SHA256.Create()) {
            var digest="sha256:"+BitConverter.ToString(sha.ComputeHash(data)).Replace("-","").ToLowerInvariant();
            if(data.Length!=asset.size || digest!=asset.digest) throw new InvalidDataException("Download verification failed.");
        }
        data.Position=0;
        var missing=new HashSet<string>(Files(),StringComparer.Ordinal);
        using(var zip=new ZipArchive(data,ZipArchiveMode.Read,true)) {
            long left=Limit*2L;
            foreach(var e in zip.Entries) {
                if(e.FullName=="disc_extracted/" && e.Length==0) continue;
                if(!missing.Remove(e.FullName) || e.Length<1 || e.Length>left)
                    throw new InvalidDataException("Unexpected ZIP contents.");
                left-=e.Length;
                using(var source=e.Open())
                using(var dest=File.Open(Path.Combine(stage,e.FullName),FileMode.CreateNew)) {
                    byte[] buf=new byte[65536];
                    int n;
                    while((n=source.Read(buf,0,buf.Length))!=0) {
                        if(dest.Length+n>e.Length) throw new InvalidDataException("Bad file size.");
                        dest.Write(buf,0,n);
                    }
                    if(dest.Length!=e.Length) throw new InvalidDataException("Incomplete file.");
                }
            }
        }
        if(missing.Count!=0) throw new InvalidDataException("Incomplete package.");
    }
    internal static void Apply(string root,string stage) {
        var undo=new Stack<Action>();
        try {
            foreach(string name in Files()) {
                string dest=Path.Combine(root,name), source=Path.Combine(stage,name), backup=source+".bak";
                if(File.Exists(dest)) {
                    if((File.GetAttributes(dest)&FileAttributes.ReparsePoint)!=0) throw new IOException("Linked file in installation.");
                    File.Move(dest,backup);
                    undo.Push(delegate { File.Move(backup,dest); });
                }
                File.Move(source,dest);
                undo.Push(delegate { File.Delete(dest); });
            }
        } catch {
            bool failed=false;
            while(undo.Count>0) try { undo.Pop()(); } catch { failed=true; }
            if(failed) throw new IOException("Rollback incomplete. Keep backups in "+stage+" and reinstall from GitHub.");
            throw;
        }
    }
    static void Install(int expected) {
        var r=Latest();
        if(VersionCode(r.tag_name)!=expected) throw new IOException("Release changed. Check again.");
        var a=Find(r);
        string root=AppDomain.CurrentDomain.BaseDirectory;
        string stage=Path.Combine(root,".update-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(stage);
        using(var data=new MemoryStream()) {
            Fetch("https://github.com/"+Project+"/releases/download/"+r.tag_name+"/"+Package,data,a.size);
            Extract(data,a,stage);
        }
        Apply(root,stage);
        // Windows keeps this process's previous executable mapped until exit.
        foreach(var file in Files()) {
            try { File.Delete(Path.Combine(stage,file+".bak")); } catch(IOException) {} catch(UnauthorizedAccessException) {}
        }
        try { Directory.Delete(stage); } catch(IOException) {}
        Process.Start(Path.Combine(root,"MSSagaLauncher.exe"));
    }
    [STAThread]
    static int Main(string[] args) {
        ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
        if(args.Length==1 && args[0]=="--check") {
            try { var r=Latest(); Find(r); return VersionCode(r.tag_name); } catch { return 0; }
        }
        int version;
        if(args.Length!=2 || args[0]!="--install" || !int.TryParse(args[1],out version) || version<=0) return 0;
        using(var mutex=new System.Threading.Mutex(false,@"Local\MSSagaNativeUpdate")) {
            try { if(!mutex.WaitOne(0)) return 1; } catch(System.Threading.AbandonedMutexException) {}
            Application.EnableVisualStyles();
            var window=new Form {Icon=System.Drawing.Icon.ExtractAssociatedIcon(Application.ExecutablePath),
                Text="Updating MS Saga Native",Width=420,Height=120,ControlBox=false,
                StartPosition=FormStartPosition.CenterScreen,FormBorderStyle=FormBorderStyle.FixedDialog};
            window.Controls.Add(new Label {Text="Downloading and verifying the GitHub release...",Left=20,Top=14,AutoSize=true});
            window.Controls.Add(new ProgressBar {Style=ProgressBarStyle.Marquee,Left=20,Top=42,Width=365});
            window.Shown+=async delegate {
                try { await Task.Run(()=>Install(version)); }
                catch(Exception ex) { MessageBox.Show(window,ex.Message+"\nClose the game and retry, or download the ZIP from GitHub Releases.","Update failed"); }
                window.Close();
            };
            Application.Run(window);
        }
        return 0;
    }
}
