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
    private readonly Button list = new(){Text="Check operational builds",AutoSize=true};
    private readonly Button historical = new(){Text="Historical USB releases",AutoSize=true};
    private string actionsToken=""; // memory only; never logged or persisted
    private readonly Button verification = new(){Text="View production verification runs",AutoSize=true};
    private readonly Button download = new(){Text="Download & validate",AutoSize=true};
    private readonly Button local = new(){Text="Open ZIP / verification report...",AutoSize=true};
    private readonly Button tool = new(){Text="Locate esptool.exe...",AutoSize=true};
    private readonly CheckBox preserve = new(){Text="Preserve user data (compatible layout only)",AutoSize=true,Checked=true};
    private readonly Button wifi = new(){Text="Configure Wi-Fi via USB...",AutoSize=true};
    private readonly Button setup = new(){Text="First-time operational setup...",AutoSize=true};
    private readonly Button flash = new(){Text="Flash ESP32",AutoSize=true,BackColor=Color.FromArgb(19,103,94),ForeColor=Color.White,FlatStyle=FlatStyle.Flat,Padding=new Padding(12,5,12,5)};
    private readonly Button monitor = new(){Text="Open serial monitor",AutoSize=true};
    private readonly Button save = new(){Text="Save log...",AutoSize=true};
    private readonly Button browser = new(){Text="Open dashboard",AutoSize=true};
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
        Text="Gaggia ESP32 Firmware Flasher v2.2 | Operational firmware downloads"; ClientSize=new Size(920,740); MinimumSize=new Size(790,640); StartPosition=FormStartPosition.CenterScreen;
        Font=new Font("Segoe UI",10); BackColor=Color.FromArgb(244,247,248); ForeColor=Color.FromArgb(27,43,49);
        var layout=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(20),ColumnCount=1,RowCount=11};
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
        for(int i=0;i<11;i++)layout.RowStyles.Add(new RowStyle(i==9?SizeType.Percent:SizeType.AutoSize,i==9?100:0));
        var heading=new Label{Text="Gaggia  /  ESP32 firmware flasher",Font=new Font("Segoe UI",20,FontStyle.Bold),AutoSize=true,Margin=new Padding(0,0,0,8)};
        var warning=new Label{Text="FLASH AND SETUP: disconnect all machine and adapter wiring. Original ESP32 / 4 MB.",ForeColor=Color.FromArgb(140,63,12),AutoSize=true,Font=new Font("Segoe UI",10,FontStyle.Bold),Margin=new Padding(0,0,0,10)};
        layout.Controls.Add(heading,0,0); layout.Controls.Add(warning,0,1);
        layout.Controls.Add(Row(new Label{Text="COM port",AutoSize=true,Padding=new Padding(0,7,0,0)},ports,refresh,new Label{Text="Flash baud",AutoSize=true,Padding=new Padding(12,7,0,0)},baud),0,2);
        layout.Controls.Add(Row(list,local,historical,verification),0,3);
        var releaseRow=new TableLayoutPanel{AutoSize=true,Dock=DockStyle.Fill,ColumnCount=2};releaseRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));releaseRow.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));releaseRow.Controls.Add(releases,0,0);releaseRow.Controls.Add(download,1,0);layout.Controls.Add(releaseRow,0,4);
        layout.Controls.Add(firmware,0,5);layout.Controls.Add(Row(tool,toolLabel,preserve),0,6);layout.Controls.Add(Row(flash,setup,monitor,save,clear,browser,wifi),0,7);layout.Controls.Add(progress,0,8);layout.Controls.Add(log,0,9);layout.Controls.Add(status,0,10);Controls.Add(layout);
        baud.Items.AddRange([115200,460800]);baud.SelectedIndex=0;
        var bundled=Path.Combine(AppContext.BaseDirectory,"tools","esptool.exe"); if(File.Exists(bundled))toolPath=bundled;
        toolLabel.Text=toolPath==null?"esptool v4.9.0 not selected": "Bundled esptool selected";
        refresh.Click+=(_,_)=>RefreshPorts(); ports.SelectedIndexChanged+=(_,_)=>UpdateUi(); releases.SelectedIndexChanged+=(_,_)=>UpdateUi();
        historical.Click+=async(_,_)=>await Work(async()=>{releases.Items.Clear();using var c=new CancellationTokenSource(TimeSpan.FromMinutes(2));var items=await ReleaseClient.List(c.Token);releases.Items.AddRange(items.Cast<object>().ToArray());if(items.Length>0)releases.SelectedIndex=0;Append($"Found {items.Length} historical isolated USB release option(s). These are not production verification runs.");Append(FirmwarePackage.VerificationNotice);});
        list.Click+=async(_,_)=>{
            if(!PromptActionsToken())return;
            await Work(async()=>{releases.Items.Clear();using var c=new CancellationTokenSource(TimeSpan.FromMinutes(3));var items=await ActionsClient.List(actionsToken,c.Token);releases.Items.AddRange(items.Cast<object>().ToArray());if(items.Length>0)releases.SelectedIndex=0;Append($"Found {items.Length} downloadable operational build(s) among the latest 15 successful runs. Expired or unverifiable artifacts are excluded.");});
        };
        verification.Click+=(_,_)=>{try{System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo("https://github.com/drinnird/Gaggia/actions/workflows/gaggia-passive-bench-firmware.yml"){UseShellExecute=true});}catch(Exception ex){Append("Open verification runs: "+ex.Message);}};
        download.Click+=async(_,_)=>{
            if(releases.SelectedItem is OperationalArtifact build){
                if(string.IsNullOrWhiteSpace(actionsToken)&&!PromptActionsToken())return;
                if(string.IsNullOrWhiteSpace(actionsToken)){Append("GitHub Actions read token required for artifact download.");return;}
                await LoadPackage(async()=>{using var c=new CancellationTokenSource(TimeSpan.FromMinutes(3));return await ActionsClient.Download(build,actionsToken,c.Token);});
            }else if(releases.SelectedItem is ReleaseItem item)await LoadPackage(async()=>{using var c=new CancellationTokenSource(TimeSpan.FromMinutes(2));return await ReleaseClient.Download(item,c.Token);});
        };
        local.Click+=async(_,_)=>{using var dialog=new OpenFileDialog{Filter="Gaggia ZIP (*.zip)|*.zip",CheckFileExists=true};if(dialog.ShowDialog(this)==DialogResult.OK)await OpenLocal(dialog.FileName);};
        tool.Click+=(_,_)=>{using var dialog=new OpenFileDialog{Filter="Espressif executable (esptool.exe)|esptool.exe",CheckFileExists=true};if(dialog.ShowDialog(this)==DialogResult.OK){toolPath=dialog.FileName;toolLabel.Text=Path.GetFileName(toolPath)+" (user-selected; trusted source required)";UpdateUi();}};
        setup.Click+=async(_,_)=>await ProvisionOperational();wifi.Click+=(_,_)=>ConfigureWifi(); flash.Click+=async(_,_)=>await Flash(); monitor.Click+=(_,_)=>ToggleMonitor(); save.Click+=(_,_)=>SaveLog(); clear.Click+=(_,_)=>ClearLog(); browser.Click+=(_,_)=>{try{System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(DashboardUrl()){UseShellExecute=true});Append((package?.Web==true||package?.Operational==true)?"Use the dashboard address shown in the serial log. Verify the HTTPS certificate fingerprint before sending passwords. Never share credentials in logs.":"Connect Windows to the open Gaggia bench Wi-Fi first; browser testing is read-only.");}catch(Exception ex){Append(ex.Message);}};
        serialTimer.Tick+=(_,_)=>ReadSerial(); portsTimer.Tick+=(_,_)=>{if(!busy&&serial==null)RefreshPorts(false);};portsTimer.Start(); FormClosing+=(_,e)=>{if(busy){e.Cancel=true;MessageBox.Show(this,"An operation is in progress. Do not disconnect the device.");}else {portsTimer.Stop();CloseMonitor();}};
        RefreshPorts();UpdateUi();Append("Check operational builds to download recent successful GitHub Actions firmware. Diagnostics remain read-only.");Append("Select the isolated board's COM port. Flash ESP32 resets the board to identify it, then asks before writing. Close other serial monitors first.");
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
        bool idle=!busy&&serial==null; ports.Enabled=baud.Enabled=refresh.Enabled=list.Enabled=historical.Enabled=local.Enabled=tool.Enabled=releases.Enabled=idle;
        setup.Enabled=idle&&ports.SelectedItem!=null;verification.Enabled=!busy;preserve.Enabled=idle;wifi.Enabled=!busy&&(serial!=null||ports.SelectedItem!=null);download.Enabled=idle&&releases.SelectedItem!=null;flash.Enabled=idle&&package!=null&&ports.SelectedItem!=null&&toolPath!=null&&File.Exists(toolPath);
        monitor.Enabled=!busy&&(serial!=null||ports.SelectedItem!=null);save.Enabled=clear.Enabled=!busy;progress.Style=busy?ProgressBarStyle.Marquee:ProgressBarStyle.Blocks;
    }
    private async Task Work(Func<Task> operation)
    {
        if(busy)return;busy=true;status.Text="Working...";UpdateUi();
        try{await operation();status.Text="Operation complete. Review the log.";}catch(Exception e){status.Text="Operation failed. Review the log.";Append("ERROR: "+e.Message);MessageBox.Show(this,e.Message,"Operation failed",MessageBoxButtons.OK,MessageBoxIcon.Error);}finally{busy=false;UpdateUi();}
    }
    private async Task LoadPackage(Func<Task<FirmwarePackage>> loader)
    {
        package=null;firmware.Text="No validated firmware loaded.";await Work(async()=>{var p=await loader();if(p.Operational&&MessageBox.Show(this,"GitHub artifact and firmware integrity validated. This is not physical qualification or a signed release. Load only for disconnected ESP32 testing, from a source commit you trust. Continue?","Operational build trust",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;package=p;firmware.Text=$"{p.Label} | Run {p.Run} | commit {p.Commit[..Math.Min(p.Commit.Length,12)]} | 4 verified images";Append(firmware.Text);});
    }
    private bool PromptActionsToken()
    {
        using var dialog=new Form{Text="GitHub Actions access",ClientSize=new Size(570,210),FormBorderStyle=FormBorderStyle.FixedDialog,StartPosition=FormStartPosition.CenterParent,MinimizeBox=false,MaximizeBox=false};
        var note=new Label{Text="Use a fine-grained GitHub token for drinnird/Gaggia with Actions: Read-only. A blank token lists public builds but cannot download. The token stays in memory only until the app closes. Never paste it into logs or chat.",Dock=DockStyle.Top,Height=90,Padding=new Padding(10)};
        var input=new TextBox{UseSystemPasswordChar=true,Text=actionsToken,Dock=DockStyle.Top,MaxLength=512};
        var create=new LinkLabel{Text="Create a fine-grained token on GitHub",Dock=DockStyle.Top,Height=30};
        create.LinkClicked+=(_,_)=>{try{System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo("https://github.com/settings/personal-access-tokens/new"){UseShellExecute=true});}catch{MessageBox.Show(dialog,"Open GitHub Settings > Developer settings > Fine-grained tokens.");}};
        var ok=new Button{Text="Continue",DialogResult=DialogResult.OK,AutoSize=true};var cancel=new Button{Text="Cancel",DialogResult=DialogResult.Cancel,AutoSize=true};
        var buttons=Row(ok,cancel);buttons.Dock=DockStyle.Bottom;dialog.Controls.Add(buttons);dialog.Controls.Add(create);dialog.Controls.Add(input);dialog.Controls.Add(note);dialog.AcceptButton=ok;dialog.CancelButton=cancel;
        if(dialog.ShowDialog(this)!=DialogResult.OK)return false;
        var candidate=input.Text.Trim();if(candidate.Length>0&&!Regex.IsMatch(candidate,@"\A[A-Za-z0-9_]+\z")){MessageBox.Show(this,"Invalid token format. Copy the GitHub token, not a URL or password.");return false;}
        actionsToken=candidate;input.Clear();return true;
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
                if(inspected.Summary is not null)ShowVerificationReport(inspected.Message,inspected.Summary);
                return;
            }
            using var c=new CancellationTokenSource(TimeSpan.FromMinutes(2));
            var p=FirmwarePackage.IsOperationalArchive(inspected.FirmwareBytes)?FirmwarePackage.LoadOperational(inspected.FirmwareBytes):await ReleaseClient.LoadLocal(inspected.FirmwareBytes,c.Token);
            if(p.Operational&&MessageBox.Show(this,"This local archive has validated structure and checksums, but is not a signed release or physically qualified. Continue only if you built it from your trusted source and the ESP32 is disconnected from all machine wiring. Load candidate?","Local build trust",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
            package=p;firmware.Text=$"{p.Label} | Run {p.Run} | commit {p.Commit[..Math.Min(p.Commit.Length,12)]} | 4 verified images";Append(firmware.Text);
        });
    }
    private void ShowVerificationReport(string message,string summary)
    {
        using var dialog=new Form{Text="Verification report - read only / not firmware",ClientSize=new Size(850,600),MinimumSize=new Size(500,350),StartPosition=FormStartPosition.CenterParent};
        var info=new Label{Text=message+"\r\nReport text is supplied by the ZIP, not independently authenticated and cannot authorize flashing.",Dock=DockStyle.Top,Height=100,Padding=new Padding(8)};
        var report=new TextBox{Text=summary.Replace("\r\n","\n").Replace("\n","\r\n"),Dock=DockStyle.Fill,Multiline=true,ReadOnly=true,WordWrap=true,ScrollBars=ScrollBars.Vertical,Font=new Font("Consolas",10)};
        dialog.Controls.Add(report);dialog.Controls.Add(info);dialog.ShowDialog(this);
    }
    private async Task Flash()
    {
        if(package==null||toolPath==null||ports.SelectedItem is not string port)return;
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
    private string DashboardUrl()
    {
        var matches=Regex.Matches(log.Text,@"(?m)^URL=(https?)://([0-9]{1,3}(?:\.[0-9]{1,3}){3})/?\r?$");
        if(matches.Count>0&&System.Net.IPAddress.TryParse(matches[matches.Count-1].Groups[2].Value,out var ip)&&ip.AddressFamily==System.Net.Sockets.AddressFamily.InterNetwork)return matches[matches.Count-1].Groups[1].Value+"://"+ip.ToString()+"/";
        return package?.Operational==true?"http://gaggia.local/":"http://192.168.4.1/";
    }
    private async Task ProvisionOperational()
    {
        if(busy||serial!=null||ports.SelectedItem is not string port)return;
        using var dialog=new Form{Text="First-time operational setup (disconnected ESP32)",ClientSize=new Size(510,340),StartPosition=FormStartPosition.CenterParent,FormBorderStyle=FormBorderStyle.FixedDialog};
        var ssid=new TextBox{Width=440,MaxLength=32};var wifiPass=new TextBox{Width=440,MaxLength=63,UseSystemPasswordChar=true};
        var owner=new TextBox{Width=440,MaxLength=128,UseSystemPasswordChar=true};var confirm=new TextBox{Width=440,MaxLength=128,UseSystemPasswordChar=true};
        var send=new Button{Text="Provision",AutoSize=true,DialogResult=DialogResult.OK};
        var panel=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.TopDown,WrapContents=false,Padding=new Padding(12)};
        panel.Controls.AddRange([new Label{Text="2.4 GHz Wi-Fi network name",AutoSize=true},ssid,new Label{Text="Wi-Fi password",AutoSize=true},wifiPass,new Label{Text="New owner passphrase (15-128 UTF-8 bytes)",AutoSize=true},owner,new Label{Text="Confirm owner passphrase",AutoSize=true},confirm,new Label{Text="Use only a physically disconnected ESP32. Existing identity is not replaced.",AutoSize=true},send]);dialog.Controls.Add(panel);dialog.AcceptButton=send;
        if(dialog.ShowDialog(this)!=DialogResult.OK)return;
        if(owner.Text!=confirm.Text){MessageBox.Show(this,"Owner passphrases differ.");return;}
        using var saveCert=new SaveFileDialog{Filter="Certificate (*.cer)|*.cer",FileName="gaggia-device.cer",OverwritePrompt=true};if(saveCert.ShowDialog(this)!=DialogResult.OK)return;
        string name=ssid.Text,wp=wifiPass.Text,op=owner.Text;wifiPass.Clear();owner.Clear();confirm.Clear();
        await Work(async()=>{await Task.Run(()=>OperationalProvisioning.Provision(port,name,wp,op,saveCert.FileName));Append("First-time identity saved and device reboot requested. Open http://gaggia.local/ or the IP printed by the serial monitor after association for HTTP firmware. Older HTTPS firmware still needs its saved certificate verified. Machine qualification is not established.");});
    }
    private void ConfigureWifi()
    {
        if(busy||ports.SelectedItem is not string)return;
        if(package?.Operational==true){MessageBox.Show(this,"Use First-time operational setup for the new firmware. Existing network changes use the machine network menu.");return;}
        using var dialog=new Form{Text="Wi-Fi setup (USB test firmware)",ClientSize=new Size(470,300),StartPosition=FormStartPosition.CenterParent,FormBorderStyle=FormBorderStyle.FixedDialog,MaximizeBox=false,MinimizeBox=false};
        var ssid=new TextBox{Width=390,MaxLength=32};var pass=new TextBox{Width=390,MaxLength=63,UseSystemPasswordChar=true};
        var remember=new CheckBox{Text="Remember on this test ESP32 (unencrypted flash)",AutoSize=true};
        var send=new Button{Text="Connect",AutoSize=true};var forget=new Button{Text="Forget network",AutoSize=true};
        var controls=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.TopDown,WrapContents=false,Padding=new Padding(12)};
        controls.Controls.AddRange([new Label{Text="Network name (SSID)",AutoSize=true},ssid,new Label{Text="Wi-Fi password (WPA2 test network)",AutoSize=true},pass,remember,Row(send,forget),new Label{Text="Use a separate test network. Requires the RC8.4.3 test candidate.",AutoSize=true}]);dialog.Controls.Add(controls);
        void Transmit(string command){try{if(serial==null)ToggleMonitor();if(serial==null)throw new IOException("Serial monitor could not be opened.");serial.WriteTimeout=1000;serial.Write(command+"\n");Append("Wi-Fi configuration sent over USB (credentials not logged). Watch the serial monitor for WEB_USB_READY and the URL.");dialog.Close();}catch(Exception e){MessageBox.Show(dialog,"USB setup failed: "+e.Message);}}
        send.Click+=(_,_)=>{var name=System.Text.Encoding.UTF8.GetBytes(ssid.Text);var secret=System.Text.Encoding.UTF8.GetBytes(pass.Text);try{if(name.Length is <1 or >32||secret.Length is <8 or >63||name.Any(x=>x<32||x==127)||secret.Any(x=>x<32||x>126)){MessageBox.Show(dialog,"Enter a valid 1-32 byte SSID and 8-63 printable ASCII password.");return;}Transmit("GAGGIA_WIFI "+(remember.Checked?"1":"0")+" "+Convert.ToHexString(name)+" "+Convert.ToHexString(secret));}finally{System.Security.Cryptography.CryptographicOperations.ZeroMemory(secret);pass.Clear();}};
        forget.Click+=(_,_)=>{if(MessageBox.Show(dialog,"Forget the saved Wi-Fi network? Profiles are not erased.","Forget Wi-Fi",MessageBoxButtons.YesNo)==DialogResult.Yes)Transmit("GAGGIA_WIFI_FORGET");};
        dialog.ShowDialog(this);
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
