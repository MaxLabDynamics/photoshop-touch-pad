using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Windows.Forms;

static class Setup
{
    const string PackageName = "com.touchpad.photoshop.local_PS.ccx";
    const string Title = "Photoshop Touch Pad 2.0.2";

    static void Extract(string file)
    {
        using (var resource = Assembly.GetExecutingAssembly().GetManifestResourceStream(PackageName))
        {
            if (resource == null) throw new InvalidOperationException("The embedded plugin package is missing.");
            using (var output = new FileStream(file, FileMode.CreateNew, FileAccess.Write)) resource.CopyTo(output);
        }
    }

    [STAThread]
    static int Main(string[] args)
    {
        if (args.Length == 2 && args[0] == "--verify-extract")
        {
            Extract(args[1]);
            return 0;
        }

        Application.EnableVisualStyles();
        if (!Environment.Is64BitOperatingSystem)
        {
            MessageBox.Show("This version requires Windows x64 and Photoshop 24.2 or later.", Title);
            return 1;
        }

        var adobe = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonProgramFiles),
            @"Adobe\Adobe Desktop Common\RemoteComponents\UPI\UnifiedPluginInstallerAgent\UnifiedPluginInstallerAgent.exe");
        if (!File.Exists(adobe))
        {
            MessageBox.Show("Adobe's plugin installer was not found. Install Photoshop through Creative Cloud Desktop, then run this setup again.", Title);
            return 1;
        }

        string folder = Path.Combine(Path.GetTempPath(), "PhotoshopTouchPad-" + Guid.NewGuid().ToString("N"));
        string package = Path.Combine(folder, PackageName);
        try
        {
            Directory.CreateDirectory(folder);
            Extract(package);
            using (var installer = Process.Start(new ProcessStartInfo(adobe, "/install \"" + package + "\"")
            {
                UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true
            }))
            {
                string output = installer.StandardOutput.ReadToEnd().Trim();
                installer.WaitForExit();
                if (installer.ExitCode != 0 || output.IndexOf("Installation Successful", StringComparison.OrdinalIgnoreCase) < 0)
                {
                    MessageBox.Show("Adobe did not confirm installation. Exit code: " + installer.ExitCode + "\n\n" + output, Title);
                    return 1;
                }
            }
            MessageBox.Show("Installation complete. Restart Photoshop if it is open, then choose Plugins > Photoshop Touch Pad > Touch Pad.", Title);
            return 0;
        }
        catch (Exception error)
        {
            MessageBox.Show(error.Message, Title);
            return 1;
        }
        finally
        {
            try { File.Delete(package); if (Directory.Exists(folder)) Directory.Delete(folder); }
            catch (IOException) {}
            catch (UnauthorizedAccessException) {}
        }
    }
}
