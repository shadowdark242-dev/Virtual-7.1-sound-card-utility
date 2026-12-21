// Per-user bootstrapper built with the Windows .NET Framework compiler.
using System;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Diagnostics;
using System.Windows.Forms;
using Microsoft.Win32;

static class Setup {
    const string Uninstall = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\Virtual71";
    const string Run = @"Software\Microsoft\Windows\CurrentVersion\Run";
    static string target = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Programs","Virtual71");
    static string link = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs),"Virtual 7.1.lnk");
    static string program = Path.Combine(target,"Virtual71.exe");
    static string setup = Path.Combine(target,"Setup.exe");
    static string self = Assembly.GetExecutingAssembly().Location;

    static bool Ask(string question) {
        return MessageBox.Show(question,"Virtual 7.1",MessageBoxButtons.YesNo,MessageBoxIcon.Question)==DialogResult.Yes;
    }
    static void Payload(bool remove) {
        using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("payload.zip"))
        using(var archive=new ZipArchive(stream,ZipArchiveMode.Read)){
            foreach(var item in archive.Entries){
                if(item.Name!=item.FullName || item.Name.Length==0)throw new InvalidDataException();
                string path=Path.Combine(target,item.Name);
                if(remove) File.Delete(path);
                else item.ExtractToFile(path,true);
            }
        }
    }
    [STAThread]
    static int Main(string[] args) {
        try {
            if(args.Length==2 && args[0]=="--verify"){
                target=Path.GetFullPath(args[1]);
                if(Directory.Exists(target))return 2;
                Directory.CreateDirectory(target);
                Payload(false);
                return File.Exists(Path.Combine(target,"Virtual71.exe")) ? 0 : 3;
            }
            if(args.Length==1 && args[0]=="--uninstall"){
                if(!Ask("Remove Virtual 7.1? Your settings, VB-Cable and HRIR files will be kept."))return 0;
                var temp=Path.Combine(Path.GetTempPath(),"Virtual71-"+Guid.NewGuid()+".exe");
                File.Copy(self,temp);
                Process.Start(temp,"--remove "+Process.GetCurrentProcess().Id);
                return 0;
            }
            if(args.Length==2 && args[0]=="--remove"){
                try { using(var parent=Process.GetProcessById(int.Parse(args[1]))) parent.WaitForExit(5000); }
                catch(ArgumentException){}
                if(!File.Exists(setup))return 2;
                Payload(true);
                File.Delete(setup);
                File.Delete(link);
                using(var key=Registry.CurrentUser.OpenSubKey(Run,true)){
                    if(key!=null)key.DeleteValue("Virtual71",false);
                }
                Registry.CurrentUser.DeleteSubKeyTree(Uninstall,false);
                if(Directory.GetFileSystemEntries(target).Length==0)Directory.Delete(target);
                MessageBox.Show("Virtual 7.1 removed.");
                return 0;
            }
            if(!Ask("Install Virtual 7.1 for this user?\n\nClose any running copy first.\n"+target+
                    "\n\nVB-Cable is optional during setup. Use Settings in the app to install the driver."))return 0;
            Directory.CreateDirectory(target);
            if((File.GetAttributes(target)&FileAttributes.ReparsePoint)!=0)throw new IOException("Unexpected installation directory.");
            Payload(false);
            if(!string.Equals(self,setup,StringComparison.OrdinalIgnoreCase))File.Copy(self,setup,true);
            dynamic shell=Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
            dynamic shortcut=shell.CreateShortcut(link);
            shortcut.TargetPath=program;
            shortcut.WorkingDirectory=target;
            shortcut.IconLocation=program+",0";
            shortcut.Save();
            using(var key=Registry.CurrentUser.CreateSubKey(Uninstall)){
                key.SetValue("DisplayName","Virtual 7.1");
                key.SetValue("DisplayVersion","0.1.4");
                key.SetValue("DisplayIcon",program);
                key.SetValue("UninstallString","\""+setup+"\" --uninstall");
            }
            Process.Start(program);
            return 0;
        } catch(Exception e){
            if(args.Length==0||args[0]!="--verify")MessageBox.Show(e.Message,"Setup error");
            return 1;
        }
    }
}
