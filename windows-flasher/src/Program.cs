using System.Drawing;
using System.Globalization;
using System.IO.Ports;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace Gaggia.Flasher;
internal static class Program
{
    [STAThread] private static void Main()
    {
        var english=CultureInfo.GetCultureInfo("en-US");
        CultureInfo.DefaultThreadCurrentCulture=english;
        CultureInfo.DefaultThreadCurrentUICulture=english;
        CultureInfo.CurrentCulture=english;
        CultureInfo.CurrentUICulture=english;
        ApplicationConfiguration.Initialize(); Application.Run(new MainForm());
    }
}
internal sealed class MainForm : Form
{
    private readonly ComboBox ports = new(){DropDownStyle=ComboBoxStyle.DropDownList,Width=135};
    private readonly ComboBox baud = new(){DropDownStyle=ComboBoxStyle.DropDownList,Width=115};
    private readonly ComboBox releases = new(){DropDownStyle=ComboBoxStyle.DropDownList,Dock=DockStyle.Fill};
    private readonly Button refresh = new(){Text="Refresh COM ports",AutoSize=true};
    private readonly Button list = new(){Text="Check GitHub releases",AutoSize=true};
    private readonly Button download = new(){Text="Download & validate",AutoSize=true};
    private readonly Button local = new(){Text="Open firmware ZIP...",AutoSize=true};
    private readonly Button tool = new(){Text="Locate esptool.exe...",AutoSize=true};
    private readonly Button flash = new(){Text="Flash ESP32",AutoSize=true,BackColor=Color.FromArgb(19,103,94),ForeColor=Color.White,FlatStyle=FlatStyle.Flat,Padding=new Padding(12,5,12,5)};
    private readonly Button monitor = new(){Text="Open serial monitor",AutoSize=true};
    private readonly Button save = new(){Text="Save log...",AutoSize=true};
    private readonly Button browser = new(){Text="Open bench dashboard",AutoSize=true};
    private readonly Button clear = new(){Text="Clear log",AutoSize=true};
    private readonly Label firmware = new(){Text="No validated firmware loaded.",AutoSize=true,MaximumSize=new Size(820,0)};
    private readonly Label toolLabel = new(){AutoSize=true,MaximumSize=new Size(820,0)};
    private readonly Label status = new(){Text="Ready. Select a COM port and firmware package.",AutoSize=true,MaximumSize=new Size(820,0)};
    private readonly TextBox log = new(){Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Both,WordWrap=false,Dock=DockStyle.Fill,Font=new Font("Consolas",10),BackColor=Color.FromArgb(24,32,37),ForeColor=Color.FromArgb(227,235,239)};
    private readonly ProgressBar progress = new(){Dock=DockStyle.Fill,Height=10,Style=ProgressBarStyle.Blocks};
    private readonly System.Windows.Forms.Timer serialTimer = new(){Interval=100};
    private readonly System.Windows.Forms.Timer portsTimer=new(){Interval=2000};
    private readonly SerialText serialText=new();
    private FirmwarePackage? package;
    private string? toolPath;
    private bool busy;
    private SerialPort? serial;
    public MainForm()
    {
        Text="Gaggia ESP32 Firmware Flasher v1.4 | Isolated USB bench"; ClientSize=new Size(920,740); MinimumSize=new Size(790,640); StartPosition=FormStartPosition.CenterScreen;
        Font=new Font("Segoe UI",10); BackColor=Color.FromArgb(244,247,248); ForeColor=Color.FromArgb(27,43,49);
        var layout=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(20),ColumnCount=1,RowCount=11};
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
        for(int i=0;i<11;i++)layout.RowStyles.Add(new RowStyle(i==9?SizeType.Percent:SizeType.AutoSize,i==9?100:0));
        var heading=new Label{Text="Gaggia  /  ESP32 firmware flasher",Font=new Font("Segoe UI",20,FontStyle.Bold),AutoSize=true,Margin=new Padding(0,0,0,8)};
        var warning=new Label{Text="USB BENCH ONLY - disconnect all machine and adapter wiring. Original ESP32 / 4 MB.",ForeColor=Color.FromArgb(140,63,12),AutoSize=true,Font=new Font("Segoe UI",10,FontStyle.Bold),Margin=new Padding(0,0,0,10)};
        layout.Controls.Add(heading,0,0); layout.Controls.Add(warning,0,1);
        layout.Controls.Add(Row(new Label{Text="COM port",AutoSize=true,Padding=new Padding(0,7,0,0)},ports,refresh,new Label{Text="Flash baud",AutoSize=true,Padding=new Padding(12,7,0,0)},baud),0,2);
        layout.Controls.Add(Row(list,local),0,3);
        var releaseRow=new TableLayoutPanel{AutoSize=true,Dock=DockStyle.Fill,ColumnCount=2};releaseRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));releaseRow.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));releaseRow.Controls.Add(releases,0,0);releaseRow.Controls.Add(download,1,0);layout.Controls.Add(releaseRow,0,4);
        layout.Controls.Add(firmware,0,5);layout.Controls.Add(Row(tool,toolLabel),0,6);layout.Controls.Add(Row(flash,monitor,save,clear,browser),0,7);layout.Controls.Add(progress,0,8);layout.Controls.Add(log,0,9);layout.Controls.Add(status,0,10);Controls.Add(layout);
        baud.Items.AddRange([115200,460800]);baud.SelectedIndex=0;
        var bundled=Path.Combine(AppContext.BaseDirectory,"tools","esptool.exe"); if(File.Exists(bundled))toolPath=bundled;
        toolLabel.Text=toolPath==null?"esptool v4.9.0 not selected": "Bundled esptool selected";
        refresh.Click+=(_,_)=>RefreshPorts(); ports.SelectedIndexChanged+=(_,_)=>UpdateUi(); releases.SelectedIndexChanged+=(_,_)=>UpdateUi();
        list.Click+=async(_,_)=>await Work(async()=>{ using var c=new CancellationTokenSource(TimeSpan.FromMinutes(2));var items=await ReleaseClient.List(c.Token);releases.Items.Clear();releases.Items.AddRange(items.Cast<object>().ToArray());if(items.Length>0)releases.SelectedIndex=0;Append($"Found {items.Length} compatible release(s). Choose a release to download.");});
        download.Click+=async(_,_)=>{if(releases.SelectedItem is ReleaseItem item)await LoadPackage(async()=>{using var c=new CancellationTokenSource(TimeSpan.FromMinutes(2));return await ReleaseClient.Download(item,c.Token);});};
        local.Click+=async(_,_)=>{using var dialog=new OpenFileDialog{Filter="Firmware ZIP (*.zip)|*.zip",CheckFileExists=true};if(dialog.ShowDialog(this)==DialogResult.OK)await LoadPackage(async()=>{using var c=new CancellationTokenSource(TimeSpan.FromMinutes(2));var bytes=await Task.Run(()=>{using var f=File.OpenRead(dialog.FileName);return FirmwarePackage.BoundedRead(f,FirmwarePackage.MaxZip);});return await ReleaseClient.LoadLocal(bytes,c.Token);});};
        tool.Click+=(_,_)=>{using var dialog=new OpenFileDialog{Filter="Espressif executable (esptool.exe)|esptool.exe",CheckFileExists=true};if(dialog.ShowDialog(this)==DialogResult.OK){toolPath=dialog.FileName;toolLabel.Text=Path.GetFileName(toolPath)+" (user-selected; trusted source required)";UpdateUi();}};
        flash.Click+=async(_,_)=>await Flash(); monitor.Click+=(_,_)=>ToggleMonitor(); save.Click+=(_,_)=>SaveLog(); clear.Click+=(_,_)=>ClearLog(); browser.Click+=(_,_)=>{try{System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(package?.Web==true?"https://192.168.4.1/":"http://192.168.4.1/"){UseShellExecute=true});Append(package?.Web==true?"Connect to Gaggia-RC842-Web-USB. Read the temporary credentials and verify the HTTPS certificate fingerprint using the local USB console before login. Never share the credentials in logs.":"Connect Windows to the open Gaggia bench Wi-Fi first; browser testing is read-only.");}catch(Exception ex){Append(ex.Message);}};
        serialTimer.Tick+=(_,_)=>ReadSerial(); portsTimer.Tick+=(_,_)=>{if(!busy&&serial==null)RefreshPorts(false);};portsTimer.Start(); FormClosing+=(_,e)=>{if(busy){e.Cancel=true;MessageBox.Show(this,"An operation is in progress. Do not disconnect the device.");}else {portsTimer.Stop();CloseMonitor();}};
        RefreshPorts();UpdateUi();Append("Select the isolated board's COM port. Flash ESP32 resets the board to identify it, then asks before writing. Close other serial monitors first.");
    }
    private static FlowLayoutPanel Row(params Control[] controls){var p=new FlowLayoutPanel{AutoSize=true,Dock=DockStyle.Fill,WrapContents=true,Margin=new Padding(0,4,0,4)};p.Controls.AddRange(controls);return p;}
    private void Append(string message)
    {
        if(IsDisposed)return;if(InvokeRequired){if(IsHandleCreated)BeginInvoke(new Action(()=>Append(message)));return;}
        if(log.TextLength>500000)log.Text=log.Text[^350000..];log.AppendText(message+Environment.NewLine);log.SelectionStart=log.TextLength;log.ScrollToCaret();
    }
    private void RefreshPorts(bool announce=true)
    {
        try
        {
            var selected=ports.SelectedItem as string;
            var available=SerialPort.GetPortNames().Where(p=>Regex.IsMatch(p,@"^COM[1-9][0-9]{0,4}$",RegexOptions.IgnoreCase)).Distinct(StringComparer.OrdinalIgnoreCase).OrderBy(p=>int.Parse(p.AsSpan(3))).ToArray();
            bool changed=!ports.Items.Cast<string>().SequenceEqual(available,StringComparer.OrdinalIgnoreCase);
            if(changed){ports.Items.Clear();ports.Items.AddRange(available.Cast<object>().ToArray());if(selected!=null&&available.Contains(selected,StringComparer.OrdinalIgnoreCase))ports.SelectedItem=available.First(p=>p.Equals(selected,StringComparison.OrdinalIgnoreCase));else if(available.Length==1)ports.SelectedIndex=0;}
            if(changed||announce){Append($"COM ports: {(available.Length==0?"none":string.Join(", ",available))}");if(available.Length==0)Append("No Windows COM device detected. Check USB data cable and Device Manager > Ports (COM & LPT); install the board's manufacturer USB-UART driver if needed.");}
        }
        catch(Exception e){if(announce)Append("COM discovery: "+e.Message);}UpdateUi();
    }
    private void UpdateUi()
    {
        bool idle=!busy&&serial==null; ports.Enabled=baud.Enabled=refresh.Enabled=list.Enabled=local.Enabled=tool.Enabled=releases.Enabled=idle;
        download.Enabled=idle&&releases.SelectedItem!=null;flash.Enabled=idle&&package!=null&&ports.SelectedItem!=null&&toolPath!=null&&File.Exists(toolPath);
        monitor.Enabled=!busy&&(serial!=null||ports.SelectedItem!=null);save.Enabled=clear.Enabled=!busy;progress.Style=busy?ProgressBarStyle.Marquee:ProgressBarStyle.Blocks;
    }
    private async Task Work(Func<Task> operation)
    {
        if(busy)return;busy=true;status.Text="Working...";UpdateUi();
        try{await operation();status.Text="Operation complete. Review the log.";}catch(Exception e){status.Text="Operation failed. Review the log.";Append("ERROR: "+e.Message);MessageBox.Show(this,e.Message,"Operation failed",MessageBoxButtons.OK,MessageBoxIcon.Error);}finally{busy=false;UpdateUi();}
    }
    private async Task LoadPackage(Func<Task<FirmwarePackage>> loader)
    {
        package=null;firmware.Text="No validated firmware loaded.";await Work(async()=>{var p=await loader();package=p;firmware.Text=$"{p.Label} | Run {p.Run} | commit {p.Commit[..12]} | 4 verified images";Append(firmware.Text);});
    }
    private async Task Flash()
    {
        if(package==null||toolPath==null||ports.SelectedItem is not string port)return;
        var p=package;var exe=Path.GetFullPath(toolPath);int speed=(int)baud.SelectedItem!;
        await Work(async()=>{
            FirmwarePackage.Require(SerialPort.GetPortNames().Contains(port,StringComparer.OrdinalIgnoreCase),"Selected COM port is no longer present.");
            string version=await FlashTool.Run(exe,["version"],TimeSpan.FromSeconds(45),Append);
            FirmwarePackage.Require(Regex.IsMatch(version,@"\bv?4\.9\.0\b"),"Use Espressif esptool v4.9.0 for this validated command format.");
            Append($"Identifying {port}: resetting the USB-only module into its serial bootloader.");
            string device=await FlashTool.Run(exe,FlashTool.Prefix(port,115200,"no_reset").Concat(["flash_id"]),TimeSpan.FromSeconds(90),Append);
            string mac=FlashTool.CheckDevice(device);Append($"Original ESP32 / 4 MB flash identified. MAC {mac}.");
            if(MessageBox.Show(this,$"Flash the {p.Label} to {port} ({mac})?\n\nThis replaces the bootloader, partition table, OTA selection and app. Existing firmware/data layout may be lost. No full-chip erase. Do not unplug, swap devices, or close this application.\n\nOnly continue if the ESP32 is physically disconnected from all machine and adapter wiring.","Confirm firmware write",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes){Append("Write cancelled; board may still be in bootloader mode.");return;}
            string directory=Path.Combine(Path.GetTempPath(),"GaggiaFlasher-"+Guid.NewGuid().ToString("N"));
            try{p.Stage(directory);Append("Writing 4 approved flash regions. Do not disconnect.");string result=await FlashTool.Run(exe,FlashTool.WriteArgs(port,speed,p,directory),TimeSpan.FromMinutes(8),Append);FlashTool.CheckWrite(result,mac);Append("SUCCESS: esptool exit 0 and four region hashes verified. Reset requested; boot has not yet been confirmed.");Append("Open the serial monitor to confirm the bench firmware boots.");}
            finally{try{if(Directory.Exists(directory))Directory.Delete(directory,true);}catch(IOException e){Append("Temporary file cleanup: "+e.Message);}catch(UnauthorizedAccessException e){Append("Temporary file cleanup: "+e.Message);}}
        });UpdateUi();
    }
    private void ToggleMonitor()
    {
        if(serial!=null){CloseMonitor();return;}if(ports.SelectedItem is not string port)return;
        try{serial=new SerialPort(port,115200,Parity.None,8,StopBits.One){DtrEnable=false,RtsEnable=false,Handshake=Handshake.None,ReadTimeout=250};serial.Open();serialTimer.Start();monitor.Text="Close serial monitor";status.Text=$"Monitoring {port} at 115200 baud (read only)";Append("--- Serial monitor opened ---");}catch(Exception e){Append("Serial monitor: "+e.Message);CloseMonitor();}UpdateUi();
    }
    private void ReadSerial(){try{if(serial!=null&&serial.BytesToRead>0){var s=serial.ReadExisting();if(s.Length>0){if(log.TextLength>500000)log.Text=log.Text[^350000..];log.AppendText(serialText.Feed(s));log.SelectionStart=log.TextLength;log.ScrollToCaret();}}}catch(Exception e){Append("Serial monitor ended: "+e.Message);CloseMonitor();}}
    private void CloseMonitor(){serialTimer.Stop();if(serial!=null)log.AppendText(serialText.Flush());try{serial?.Dispose();}catch(Exception e){Append("Close monitor: "+e.Message);}serial=null;monitor.Text="Open serial monitor";UpdateUi();}
    private void ClearLog(){if(busy)return;serialText.Reset();log.Clear();}
    private void SaveLog(){using var d=new SaveFileDialog{Filter="Text log (*.txt)|*.txt",FileName="Gaggia-flasher-log.txt"};if(d.ShowDialog(this)==DialogResult.OK){try{File.WriteAllText(d.FileName,log.Text);}catch(Exception e){MessageBox.Show(this,e.Message);}}}
}
