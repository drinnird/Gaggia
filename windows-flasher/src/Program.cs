using System.Drawing;
using System.Globalization;
using System.IO.Ports;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace Gaggia.Flasher;
internal static class Program
{
    [STAThread] private static void Main(string[] args)
    {
        // Build-only smoke test: confirm the renamed apphost loads the managed app.
        if (args.Length == 1 && args[0] == "--launcher-smoke-test") return;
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
    private readonly Button list = new(){Text="Check operational builds",AutoSize=true};
    private readonly Button download = new(){Text="Download",AutoSize=true};
    private readonly Button local = new(){Text="Open local firmware ZIP file...",AutoSize=true};
    private readonly CheckBox preserve = new(){Text="Preserve user data (compatible layout only)",AutoSize=true,Checked=true};
    private readonly Button wifi = new(){Text="Configure Wi-Fi via USB...",AutoSize=true};
    private readonly Button erase = new(){Text="Erase entire flash...",AutoSize=true};
    private readonly Button flash = new(){Text="Flash ESP32",AutoSize=true,BackColor=Color.FromArgb(19,103,94),ForeColor=Color.White,FlatStyle=FlatStyle.Flat,Padding=new Padding(12,5,12,5)};
    private readonly Button monitor = new(){Text="Open serial monitor",AutoSize=true};
    private readonly Button save = new(){Text="Save log...",AutoSize=true};
    private readonly Button browser = new(){Text="gaggia.local",AutoSize=true};
    private readonly Button clear = new(){Text="Clear log",AutoSize=true};
    private readonly Label firmware = new(){Text="No validated firmware loaded.",AutoSize=true,MaximumSize=new Size(820,0)};
    private readonly Label status = new(){Text="Ready. Select a COM port and firmware package.",AutoSize=true,MaximumSize=new Size(820,0)};
    private readonly TextBox log = new(){Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Both,WordWrap=false,Dock=DockStyle.Fill,Font=new Font("Consolas",10),BackColor=Color.FromArgb(24,32,37),ForeColor=Color.FromArgb(227,235,239)};
    private readonly ProgressBar progress = new(){Dock=DockStyle.Fill,Height=10,Style=ProgressBarStyle.Blocks};
    private readonly System.Windows.Forms.Timer serialTimer = new(){Interval=100};
    private readonly System.Windows.Forms.Timer portsTimer=new(){Interval=2000};
    private readonly SerialText serialText=new();
    private FirmwarePackage? package;
    private readonly string toolPath=Path.Combine(AppContext.BaseDirectory,"tools","esptool.exe");
    private bool busy;
    private SerialPort? serial;
    public MainForm()
    {
        Text="Gaggia ESP32 Firmware Flasher v1.1.1 | Operational firmware"; ClientSize=new Size(920,760); MinimumSize=new Size(790,680); StartPosition=FormStartPosition.CenterScreen;
        Font=new Font("Segoe UI",10); BackColor=Color.FromArgb(244,247,248); ForeColor=Color.FromArgb(27,43,49);
        // Give every control row its preferred height; only the serial console
        // receives the remaining client area. Avoid nested Fill-docked GroupBoxes,
        // whose preferred heights can consume the console at small window sizes.
        var layout=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(14),ColumnCount=1,RowCount=14};
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
        for(int i=0;i<14;i++)layout.RowStyles.Add(i switch
        {
            10=>new RowStyle(SizeType.Absolute,14),
            12=>new RowStyle(SizeType.Percent,100),
            _=>new RowStyle(SizeType.AutoSize)
        });
        var heading=new Label{Text="Gaggia  /  ESP32 firmware flasher",Font=new Font("Segoe UI",18,FontStyle.Bold),AutoSize=true,Margin=new Padding(0,0,0,4)};
        var warning=new Label{Text="FLASH AND SETUP: disconnect all machine and adapter wiring. Original ESP32 / 4 MB.",ForeColor=Color.FromArgb(140,63,12),AutoSize=true,Font=new Font("Segoe UI",10,FontStyle.Bold),Margin=new Padding(0,0,0,6),MaximumSize=new Size(740,0)};
        layout.Controls.Add(heading,0,0); layout.Controls.Add(warning,0,1);
        layout.Controls.Add(Row(list,local),0,2);
        var releaseRow=new TableLayoutPanel{AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,Dock=DockStyle.Top,ColumnCount=2,RowCount=1,Margin=new Padding(0,2,0,2)};
        releaseRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));releaseRow.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));releaseRow.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        releaseRow.Controls.Add(releases,0,0);releaseRow.Controls.Add(download,1,0);layout.Controls.Add(releaseRow,0,3);
        layout.Controls.Add(firmware,0,4);
        layout.Controls.Add(new Label{Text="USB Operations",AutoSize=true,Font=new Font("Segoe UI",10,FontStyle.Bold),Margin=new Padding(0,5,0,0)},0,5);
        layout.Controls.Add(Row(new Label{Text="COM port",AutoSize=true,Padding=new Padding(0,6,0,0)},ports,refresh,new Label{Text="Flash baud",AutoSize=true,Padding=new Padding(12,6,0,0)},baud),0,6);
        layout.Controls.Add(Row(flash,preserve),0,7);
        layout.Controls.Add(Row(erase,monitor),0,8);
        layout.Controls.Add(Row(new Label{Text="Networking",AutoSize=true,Font=new Font("Segoe UI",10,FontStyle.Bold),Padding=new Padding(0,6,6,0)},wifi,browser),0,9);
        progress.Margin=new Padding(0,3,0,3);
        layout.Controls.Add(progress,0,10);
        var consoleHeader=new TableLayoutPanel{AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,Dock=DockStyle.Top,ColumnCount=3,RowCount=1,Margin=new Padding(0,2,0,0)};
        consoleHeader.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
        consoleHeader.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));consoleHeader.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));consoleHeader.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        consoleHeader.Controls.Add(new Label{Text="Serial console",AutoSize=true,Font=new Font("Segoe UI",10,FontStyle.Bold),Anchor=AnchorStyles.Left},0,0);
        consoleHeader.Controls.Add(save,1,0);consoleHeader.Controls.Add(clear,2,0);
        log.MinimumSize=new Size(0,120);log.Margin=new Padding(0,2,0,2);
        layout.Controls.Add(consoleHeader,0,11);layout.Controls.Add(log,0,12);layout.Controls.Add(status,0,13);Controls.Add(layout);
        baud.Items.AddRange([115200,460800]);baud.SelectedIndex=0;
        refresh.Click+=(_,_)=>RefreshPorts(); ports.SelectedIndexChanged+=(_,_)=>UpdateUi(); releases.SelectedIndexChanged+=(_,_)=>UpdateUi();
        list.Click+=async(_,_)=>await Work(async()=>{releases.Items.Clear();using var c=new CancellationTokenSource(TimeSpan.FromMinutes(2));var items=await ReleaseClient.ListOperational(c.Token);releases.Items.AddRange(items.Cast<object>().ToArray());if(items.Length>0)releases.SelectedIndex=0;Append($"Found {items.Length} public operational firmware build(s).");if(items.Length==0)Append("Push firmware with the public-release workflow first, or open an existing local ZIP.");});
        download.Click+=async(_,_)=>{
            if(releases.SelectedItem is OperationalRelease build){
                await LoadPackage(async()=>{using var c=new CancellationTokenSource(TimeSpan.FromMinutes(2));return await ReleaseClient.DownloadOperational(build,c.Token);});
            }
        };
        local.Click+=async(_,_)=>{using var dialog=new OpenFileDialog{Filter="Gaggia ZIP (*.zip)|*.zip",CheckFileExists=true};if(dialog.ShowDialog(this)==DialogResult.OK)await OpenLocal(dialog.FileName);};
        erase.Click+=async(_,_)=>await EraseFlash();wifi.Click+=async(_,_)=>await ConfigureWifi(); flash.Click+=async(_,_)=>await Flash(); monitor.Click+=(_,_)=>ToggleMonitor(); save.Click+=(_,_)=>SaveLog(); clear.Click+=(_,_)=>ClearLog(); browser.Click+=(_,_)=>{try{System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo("http://gaggia.local/"){UseShellExecute=true});Append("Opening http://gaggia.local/. If hostname discovery fails, use the IP address printed in the serial log.");}catch(Exception ex){Append(ex.Message);}};
        serialTimer.Tick+=(_,_)=>ReadSerial(); portsTimer.Tick+=(_,_)=>{if(!busy&&serial==null)RefreshPorts(false);};portsTimer.Start(); FormClosing+=(_,e)=>{if(busy){e.Cancel=true;MessageBox.Show(this,"An operation is in progress. Do not disconnect the device.");}else {portsTimer.Stop();CloseMonitor();}};
        RefreshPorts();UpdateUi();if(!File.Exists(toolPath))Append("Bundled tools/esptool.exe is missing. Extract the complete flasher release ZIP again.");Append("Check operational builds to download public operational firmware releases.");Append("Select the isolated board's COM port. Flash ESP32 resets the board to identify it, then asks before writing. Close other serial monitors first.");
    }
    private static FlowLayoutPanel Row(params Control[] controls)
    {
        var p=new FlowLayoutPanel{AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,Dock=DockStyle.Top,WrapContents=false,Margin=new Padding(0,1,0,1)};
        p.Controls.AddRange(controls);return p;
    }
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
        bool idle=!busy&&serial==null; ports.Enabled=baud.Enabled=refresh.Enabled=list.Enabled=local.Enabled=releases.Enabled=idle;
        erase.Enabled=idle&&ports.SelectedItem!=null&&File.Exists(toolPath);preserve.Enabled=idle;wifi.Enabled=idle&&ports.SelectedItem!=null;download.Enabled=idle&&releases.SelectedItem!=null;flash.Enabled=idle&&package!=null&&ports.SelectedItem!=null&&File.Exists(toolPath);
        monitor.Enabled=!busy&&(serial!=null||ports.SelectedItem!=null);save.Enabled=clear.Enabled=!busy;progress.Style=busy?ProgressBarStyle.Marquee:ProgressBarStyle.Blocks;
    }
    private async Task Work(Func<Task> operation)
    {
        if(busy)return;busy=true;status.Text="Working...";UpdateUi();
        try{await operation();status.Text="Operation complete. Review the log.";}catch(Exception e){status.Text="Operation failed. Review the log.";Append("ERROR: "+e.Message);MessageBox.Show(this,e.Message,"Operation failed",MessageBoxButtons.OK,MessageBoxIcon.Error);}finally{busy=false;UpdateUi();}
    }
    private async Task LoadPackage(Func<Task<FirmwarePackage>> loader)
    {
        package=null;firmware.Text="No validated firmware loaded.";await Work(async()=>{var p=await loader();package=p;firmware.Text=$"{p.Label} | Run {p.Run} | commit {p.Commit[..Math.Min(p.Commit.Length,12)]} | 4 verified images";Append(firmware.Text);});
    }
    private async Task OpenLocal(string path)
    {
        // Clear any old flash authorization before inspecting any new archive.
        package=null;firmware.Text="No validated firmware loaded.";
        await Work(async()=>{
            var inspected=await Task.Run(()=>{using var f=File.OpenRead(path);return FirmwarePackage.InspectLocal(f);});
            if(inspected.FirmwareBytes is null)
            {
                firmware.Text="Read-only archive. No firmware loaded; Flash ESP32 disabled.";
                Append(inspected.Message);
                
                return;
            }
            using var c=new CancellationTokenSource(TimeSpan.FromMinutes(2));
            var p=FirmwarePackage.IsOperationalArchive(inspected.FirmwareBytes)?FirmwarePackage.LoadOperational(inspected.FirmwareBytes):await ReleaseClient.LoadLocal(inspected.FirmwareBytes,c.Token);

            package=p;firmware.Text=$"{p.Label} | Run {p.Run} | commit {p.Commit[..Math.Min(p.Commit.Length,12)]} | 4 verified images";Append(firmware.Text);
        });
    }
    private async Task Flash()
    {
        if(package==null||!File.Exists(toolPath)||ports.SelectedItem is not string port)return;
        var p=package;var exe=Path.GetFullPath(toolPath);int speed=(int)baud.SelectedItem!;bool keep=preserve.Checked;
        await Work(async()=>{
            FirmwarePackage.Require(SerialPort.GetPortNames().Contains(port,StringComparer.OrdinalIgnoreCase),"Selected COM port is no longer present.");
            string version=await FlashTool.Run(exe,["version"],TimeSpan.FromSeconds(45),Append);
            FirmwarePackage.Require(Regex.IsMatch(version,@"\bv?4\.9\.0\b"),"Use Espressif esptool v4.9.0 for this validated command format.");
            Append($"Identifying {port}: resetting the USB-only module into its serial bootloader.");
            string device=await FlashTool.Run(exe,FlashTool.Prefix(port,115200,"no_reset").Concat(["flash_id"]),TimeSpan.FromSeconds(90),Append);
            string mac=FlashTool.CheckDevice(device);Append($"Original ESP32 / 4 MB flash identified. MAC {mac}.");
            string directory=Path.Combine(Path.GetTempPath(),"GaggiaFlasher-"+Guid.NewGuid().ToString("N"));
            try{
                p.Stage(directory);
                if(keep){
                    foreach(var part in p.Parts.Where(x=>x.Name is "bootloader.bin" or "partitions.bin")){
                        string readback=Path.Combine(directory,"current-"+part.Name);
                        string check=await FlashTool.Run(exe,FlashTool.Prefix(port,115200,"no_reset").Concat(["read_flash",$"0x{part.Offset:x}",part.Data.Length.ToString(CultureInfo.InvariantCulture),readback]),TimeSpan.FromMinutes(2),Append);
                        FlashTool.CheckIdentity(check,mac);FlashTool.CheckPreserveRegion(part,File.ReadAllBytes(readback));
                    }
                    Append("Preserve preflight passed: bootloader and partition table match exactly.");
                }
                string effect=keep?"Only application and OTA selection will be written. Data partitions will not be erased. Firmware must support the existing data schema.":"All four firmware regions will be written. Existing user data may become inaccessible if the layout changes. This is NOT a factory reset; no full-chip erase.";
                if(MessageBox.Show(this,$"Flash the {p.Label} to {port} ({mac})?\n\n{effect}\n\nOnly continue if physically disconnected from all machine and adapter wiring. Do not unplug or swap boards.","Confirm firmware write",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes){Append("Write cancelled; board may still be in bootloader mode.");return;}
                int count=keep?2:4;Append($"Writing {count} validated flash regions. Do not disconnect.");
                string result=await FlashTool.Run(exe,FlashTool.WriteArgs(port,speed,p,directory,keep),TimeSpan.FromMinutes(8),Append);FlashTool.CheckWrite(result,mac,count);Append($"SUCCESS: {count} region hashes verified. Boot not yet confirmed.");
            }
            finally{try{if(Directory.Exists(directory))Directory.Delete(directory,true);}catch(IOException e){Append("Temporary file cleanup: "+e.Message);}catch(UnauthorizedAccessException e){Append("Temporary file cleanup: "+e.Message);}}
        });UpdateUi();
    }
    private async Task EraseFlash()
    {
        if(busy||serial!=null||!File.Exists(toolPath)||ports.SelectedItem is not string port)return;
        var exe=Path.GetFullPath(toolPath);
        await Work(async()=>{
            if(MessageBox.Show(this,$"Erase all 4 MB on {port}? This deletes firmware, LittleFS, Wi-Fi, profiles and calibration. The ESP32 must be disconnected from the machine. Flash firmware again afterwards.","Erase entire flash",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
            string version=await FlashTool.Run(exe,["version"],TimeSpan.FromSeconds(45),Append);
            FirmwarePackage.Require(Regex.IsMatch(version,@"\bv?4\.9\.0\b"),"Use Espressif esptool v4.9.0.");
            var id=await FlashTool.Run(exe,FlashTool.Prefix(port,115200,"no_reset").Concat(["flash_id"]),TimeSpan.FromSeconds(90),Append);
            string mac=FlashTool.CheckDevice(id);
            var result=await FlashTool.Run(exe,FlashTool.EraseArgs(port),TimeSpan.FromMinutes(3),Append);
            FlashTool.CheckIdentity(result,mac);FirmwarePackage.Require(result.Contains("Chip erase completed successfully",StringComparison.OrdinalIgnoreCase),"Erase completion not confirmed. Review the log.");
            preserve.Checked=false;Append("Entire flash erased. Flash the loaded firmware next with Preserve user data unchecked, then Configure Wi-Fi via USB.");
        });
    }
    private async Task ConfigureWifi()
    {
        if(busy||serial!=null||ports.SelectedItem is not string port)return;
        using var dialog=new Form{Text="Configure Wi-Fi via USB",ClientSize=new Size(500,225),StartPosition=FormStartPosition.CenterParent,FormBorderStyle=FormBorderStyle.FixedDialog,MaximizeBox=false,MinimizeBox=false};
        var ssid=new TextBox{Width=420,MaxLength=32};var pass=new TextBox{Width=420,MaxLength=63,UseSystemPasswordChar=true};
        var send=new Button{Text="Connect",AutoSize=true,DialogResult=DialogResult.OK};
        var panel=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.TopDown,WrapContents=false,Padding=new Padding(12)};
        panel.Controls.AddRange([new Label{Text="2.4 GHz Wi-Fi network (SSID)",AutoSize=true},ssid,new Label{Text="Wi-Fi password",AutoSize=true},pass,new Label{Text="Use a disconnected ESP32. If needed, tap EN/RESET during setup.",AutoSize=true},send]);dialog.Controls.Add(panel);dialog.AcceptButton=send;
        if(dialog.ShowDialog(this)!=DialogResult.OK)return;
        string name=ssid.Text,wp=pass.Text;pass.Clear();
        await Work(async()=>{await Task.Run(()=>OperationalProvisioning.Configure(port,name,wp));Append("Wi-Fi saved. Device reboot requested. Open the serial monitor for the assigned HTTP URL.");});
    }
    private void ToggleMonitor()
    {
        if(serial!=null){CloseMonitor();return;}if(ports.SelectedItem is not string port)return;
        try{serial=new SerialPort(port,115200,Parity.None,8,StopBits.One){DtrEnable=false,RtsEnable=false,Handshake=Handshake.None,ReadTimeout=250};serial.Open();serialTimer.Start();monitor.Text="Close serial monitor";status.Text=$"Monitoring {port} at 115200 baud";Append("--- Serial monitor opened ---");}catch(Exception e){Append("Serial monitor: "+e.Message);CloseMonitor();}UpdateUi();
    }
    private void ReadSerial(){try{if(serial!=null&&serial.BytesToRead>0){var s=serial.ReadExisting();if(s.Length>0){if(log.TextLength>500000)log.Text=log.Text[^350000..];log.AppendText(serialText.Feed(s));log.SelectionStart=log.TextLength;log.ScrollToCaret();}}}catch(Exception e){Append("Serial monitor ended: "+e.Message);CloseMonitor();}}
    private void CloseMonitor(){serialTimer.Stop();if(serial!=null)log.AppendText(serialText.Flush());try{serial?.Dispose();}catch(Exception e){Append("Close monitor: "+e.Message);}serial=null;monitor.Text="Open serial monitor";UpdateUi();}
    private void ClearLog(){if(busy)return;serialText.Reset();log.Clear();}
    private void SaveLog(){using var d=new SaveFileDialog{Filter="Text log (*.txt)|*.txt",FileName="Gaggia-flasher-log.txt"};if(d.ShowDialog(this)==DialogResult.OK){try{File.WriteAllText(d.FileName,log.Text);}catch(Exception e){MessageBox.Show(this,e.Message);}}}
}
