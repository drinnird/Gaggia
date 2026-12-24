// Runs on Windows' built-in .NET Framework, not on the .NET 10 runtime.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Net;
using System.Security.Cryptography;
using System.Threading.Tasks;
using System.Windows.Forms;
using Microsoft.Win32;

internal static class Launcher
{
    private static readonly string BasePath = AppDomain.CurrentDomain.BaseDirectory;
    private static readonly Version Required = new Version(RuntimeAsset.MinimumVersion);

    [STAThread]
    private static int Main(string[] args)
    {
        if (args.Length == 1 && args[0] == "--self-test") return SelfTest();
        string root = FindRuntime();
        if (args.Length == 1 && args[0] == "--check-runtime") return root == null ? 1 : 0;
        bool smokeTest = args.Length == 1 && args[0] == "--launcher-smoke-test";
        if (smokeTest && root == null) return 1;
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        try
        {
            if (!File.Exists(Path.Combine(BasePath, "GaggiaFlasher.App.exe")))
                throw new FileNotFoundException("Extract the entire flasher ZIP before opening GaggiaFlasher.exe.");
            if (root == null)
            {
                using (var form = new InstallForm())
                {
                    if (form.ShowDialog() != DialogResult.OK) return 1;
                }
                root = FindRuntime();
                if (root == null) throw new InvalidOperationException("The runtime is still unavailable. Restart Windows if the installer requested it, then reopen the flasher.");
            }
            var start = new ProcessStartInfo(Path.Combine(BasePath, "GaggiaFlasher.App.exe"));
            start.WorkingDirectory = BasePath;
            start.UseShellExecute = false;
            start.EnvironmentVariables["DOTNET_ROOT_X64"] = root;
            start.EnvironmentVariables["DOTNET_ROOT"] = root;
            if (smokeTest) start.Arguments = "--launcher-smoke-test";
            using (var process = Process.Start(start))
            {
                if (process == null) throw new InvalidOperationException("Could not start the flasher.");
                if (smokeTest) { process.WaitForExit(); return process.ExitCode; }
            }
            return 0;
        }
        catch (Exception ex)
        {
            if (!smokeTest) MessageBox.Show(ex.Message, "Gaggia Flasher", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }

    private static IEnumerable<string> RuntimeRoots()
    {
        // Prefer the registered x64 installation, then the normal Windows location.
        string registered = null;
        try
        {
            using (var hive = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, RegistryView.Registry64))
            using (var key = hive.OpenSubKey(@"SOFTWARE\dotnet\Setup\InstalledVersions\x64"))
                if (key != null) registered = key.GetValue("InstallLocation") as string;
        }
        catch { }
        yield return registered;
        yield return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), "dotnet");
        yield return Environment.GetEnvironmentVariable("DOTNET_ROOT_X64");
        yield return Environment.GetEnvironmentVariable("DOTNET_ROOT");
    }

    private static bool StableCompatible(string value)
    {
        Version v;
        return Version.TryParse(value, out v) && v.Major == Required.Major && v >= Required;
    }

    private static bool HasFramework(string root, string name, string file)
    {
        string path = Path.Combine(root, "shared", name);
        if (!Directory.Exists(path)) return false;
        foreach (string dir in Directory.GetDirectories(path))
            if (StableCompatible(Path.GetFileName(dir)) && File.Exists(Path.Combine(dir, file))) return true;
        return false;
    }

    private static bool IsX64Exe(string path)
    {
        if (!File.Exists(path)) return false;
        using (var reader = new BinaryReader(File.OpenRead(path)))
        {
            if (reader.ReadUInt16() != 0x5a4d) return false;
            reader.BaseStream.Position = 0x3c;
            reader.BaseStream.Position = reader.ReadInt32();
            return reader.ReadUInt32() == 0x4550 && reader.ReadUInt16() == 0x8664;
        }
    }

    private static bool HasRuntime(string root)
    {
        if (String.IsNullOrWhiteSpace(root)) return false;
        try
        {
            if (!IsX64Exe(Path.Combine(root, "dotnet.exe"))) return false;
            if (!HasFramework(root, "Microsoft.NETCore.App", "coreclr.dll") ||
                !HasFramework(root, "Microsoft.WindowsDesktop.App", "System.Windows.Forms.dll")) return false;
            string fxr = Path.Combine(root, "host", "fxr");
            if (!Directory.Exists(fxr)) return false;
            foreach (string dir in Directory.GetDirectories(fxr))
                if (File.Exists(Path.Combine(dir, "hostfxr.dll"))) return true;
        }
        catch { }
        return false;
    }

    internal static string FindRuntime()
    {
        foreach (string root in RuntimeRoots()) if (HasRuntime(root)) return root;
        return null;
    }

    private static int SelfTest()
    {
        string root = Path.Combine(Path.GetTempPath(), "gaggia-launcher-test-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        try
        {
            if (HasRuntime(root) || StableCompatible("9.0.99") || StableCompatible("11.0.0") || StableCompatible("10.0.99-preview.1") || !StableCompatible(RuntimeAsset.MinimumVersion)) return 1;
            // A minimal PE header is sufficient for the architecture detection unit test.
            using (var writer = new BinaryWriter(File.Create(Path.Combine(root, "dotnet.exe"))))
            {
                writer.Write((ushort)0x5a4d); writer.BaseStream.Position = 0x3c; writer.Write(0x40);
                writer.Write((uint)0x4550); writer.Write((ushort)0x8664);
            }
            string core = Path.Combine(root, "shared", "Microsoft.NETCore.App", RuntimeAsset.MinimumVersion);
            string desktop = Path.Combine(root, "shared", "Microsoft.WindowsDesktop.App", RuntimeAsset.MinimumVersion);
            string fxr = Path.Combine(root, "host", "fxr", RuntimeAsset.MinimumVersion);
            Directory.CreateDirectory(core); Directory.CreateDirectory(desktop); Directory.CreateDirectory(fxr);
            File.WriteAllText(Path.Combine(core, "coreclr.dll"), "test");
            File.WriteAllText(Path.Combine(fxr, "hostfxr.dll"), "test");
            if (HasRuntime(root)) return 2;
            File.WriteAllText(Path.Combine(desktop, "System.Windows.Forms.dll"), "test");
            if (!HasRuntime(root)) return 3;
            using (var writer = new BinaryWriter(File.OpenWrite(Path.Combine(root, "dotnet.exe"))))
            { writer.BaseStream.Position = 0x44; writer.Write((ushort)0x14c); }
            return HasRuntime(root) ? 4 : 0;
        }
        finally { Directory.Delete(root, true); }
    }
}

internal sealed class InstallForm : Form
{
    private readonly Label status;
    private readonly ProgressBar progress;
    private readonly Button install;
    private readonly Button cancel;
    private bool busy;

    internal InstallForm()
    {
        Text = "Gaggia Flasher - First launch";
        StartPosition = FormStartPosition.CenterScreen;
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MaximizeBox = false; MinimizeBox = false;
        AutoScaleMode = AutoScaleMode.Font;
        ClientSize = new Size(490, 200);
        var heading = new Label { Text = ".NET 10 Desktop Runtime is required", Font = new Font(Font, FontStyle.Bold), AutoSize = true, Location = new Point(18, 16) };
        status = new Label { Text = "Download and install it once. Gaggia Flasher will open automatically when installation finishes.", Location = new Point(18, 47), Size = new Size(454, 52) };
        progress = new ProgressBar { Location = new Point(18, 112), Size = new Size(454, 18) };
        install = new Button { Text = "Download and install", Location = new Point(218, 150), Size = new Size(157, 32) };
        cancel = new Button { Text = "Cancel", Location = new Point(384, 150), Size = new Size(88, 32), DialogResult = DialogResult.Cancel };
        Controls.AddRange(new Control[] { heading, status, progress, install, cancel });
        AcceptButton = install; CancelButton = cancel;
        install.Click += InstallClicked;
        FormClosing += delegate(object sender, FormClosingEventArgs e) { if (busy) e.Cancel = true; };
    }

    private async void InstallClicked(object sender, EventArgs e)
    {
        if (busy) return;
        if (Launcher.FindRuntime() != null) { DialogResult = DialogResult.OK; Close(); return; }
        busy = true; install.Enabled = false; cancel.Enabled = false;
        string folder = Path.Combine(Path.GetTempPath(), "gaggia-dotnet-" + Guid.NewGuid().ToString("N"));
        string file = Path.Combine(folder, "windowsdesktop-runtime-win-x64.exe");
        bool ready = false;
        try
        {
            Directory.CreateDirectory(folder);
            ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls12;
            status.Text = "Downloading Microsoft .NET Desktop Runtime " + RuntimeAsset.Version + "...";
            progress.Style = ProgressBarStyle.Continuous; progress.Value = 0;
            using (var client = new WebClient())
            {
                client.Headers[HttpRequestHeader.UserAgent] = "GaggiaFlasher/1.0";
                client.DownloadProgressChanged += delegate(object s, DownloadProgressChangedEventArgs a) { progress.Value = Math.Max(0, Math.Min(100, a.ProgressPercentage)); };
                await client.DownloadFileTaskAsync(new Uri(RuntimeAsset.Url), file);
            }
            status.Text = "Installing runtime. Approve the Windows installation prompt if shown...";
            progress.Style = ProgressBarStyle.Marquee;
            int exitCode = await Task.Run(delegate
            {
                using (var stream = File.OpenRead(file))
                using (var sha = SHA512.Create())
                {
                    string hash = BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "");
                    if (!String.Equals(hash, RuntimeAsset.Sha512, StringComparison.OrdinalIgnoreCase)) throw new InvalidDataException("The runtime download is incomplete or does not match Microsoft's installer. Try again.");
                }
                var start = new ProcessStartInfo(file, "/install /quiet /norestart") { UseShellExecute = true, Verb = "runas" };
                using (var p = Process.Start(start)) { if (p == null) throw new InvalidOperationException("Could not start the runtime installer."); p.WaitForExit(); return p.ExitCode; }
            });
            if (exitCode != 0 && exitCode != 3010) throw new InvalidOperationException("Runtime installer returned code " + exitCode + ".");
            ready = Launcher.FindRuntime() != null;
            if (!ready) throw new InvalidOperationException(exitCode == 3010 ? "Installation requires a Windows restart. Reopen Gaggia Flasher after restarting." : "Installation completed but the x64 Desktop Runtime could not be found. Reopen the flasher after checking the installation.");
        }
        catch (Exception ex)
        {
            status.Text = ex.Message;
            MessageBox.Show(this, ex.Message, "Runtime installation", MessageBoxButtons.OK, MessageBoxIcon.Information);
        }
        finally
        {
            try { Directory.Delete(folder, true); } catch { }
            busy = false; cancel.Enabled = true; install.Enabled = true; progress.Style = ProgressBarStyle.Continuous;
        }
        if (ready) { DialogResult = DialogResult.OK; Close(); }
    }
}
