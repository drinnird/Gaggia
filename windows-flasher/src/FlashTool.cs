using System.Diagnostics;
using System.Text.RegularExpressions;
namespace Gaggia.Flasher;
internal static class FlashTool
{
    internal static string[] Prefix(string port, int baud, string after)
    {
        FirmwarePackage.Require(Regex.IsMatch(port, @"\ACOM[1-9][0-9]{0,4}\z",RegexOptions.IgnoreCase), "Invalid COM port.");
        FirmwarePackage.Require(baud is 115200 or 460800, "Unsupported baud rate.");
        return ["--chip","esp32","--port",port,"--baud",baud.ToString(System.Globalization.CultureInfo.InvariantCulture),"--before","default_reset","--after",after];
    }
    internal static string[] EraseArgs(string port)=>Prefix(port,115200,"no_reset").Concat(["erase_flash"]).ToArray();
    internal static string[] WriteArgs(string port,int baud,FirmwarePackage package,string directory,bool preserve=false)
    {
        return Prefix(port,baud,"hard_reset").Concat(["write_flash","--flash_mode","dio","--flash_freq","40m","--flash_size","4MB"])
            .Concat(package.Parts.Where(p=>!preserve||p.Name is "boot_app0.bin" or "firmware.bin").SelectMany(p => new[]{ $"0x{p.Offset:x}",Path.Combine(directory,p.Name)})).ToArray();
    }
    internal static string CheckDevice(string output)
    {
        FirmwarePackage.Require(Regex.IsMatch(output,@"(?im)^Chip is ESP32(?:[- (]|$)") && !Regex.IsMatch(output,@"(?im)^Chip is ESP32-(?:S[0-9]|C[0-9]|H[0-9]|P[0-9])"), "Not an original ESP32.");
        FirmwarePackage.Require(Regex.IsMatch(output,@"(?im)^Detected flash size:\s*4\s*MB\s*$"), "Expected a detected 4 MB flash chip.");
        var mac=Regex.Match(output,@"(?im)^MAC:\s*([0-9a-f]{2}(?::[0-9a-f]{2}){5})\s*$"); FirmwarePackage.Require(mac.Success,"Could not identify device MAC."); return mac.Groups[1].Value;
    }
    internal static void CheckIdentity(string output,string mac)
    {
        FirmwarePackage.Require(Regex.IsMatch(output,@"(?im)^MAC:\s*"+Regex.Escape(mac)+@"\s*$"),"Device identity changed or was not reported.");
    }
    internal static void CheckPreserveRegion(FlashPart part,byte[] actual)
    {
        FirmwarePackage.Require((part.Name is "partitions.bin" or "bootloader.bin") && actual.AsSpan().SequenceEqual(part.Data),"Preserve mode refused: existing "+part.Name+" differs from candidate. No write performed.");
    }
    internal static void CheckWrite(string output,string mac,int count=4)
    {
        FirmwarePackage.Require(Regex.IsMatch(output,@"(?im)^MAC:\s*"+Regex.Escape(mac)+@"\s*$"),"Device identity changed or was not reported. Flash outcome uncertain.");
        FirmwarePackage.Require(Regex.Matches(output,@"(?im)^Hash of data verified\.\s*$").Count==count,"Expected flash-region verification messages were not received. Flash outcome uncertain.");
    }
    internal static async Task<string> Run(string exe,IEnumerable<string> args,TimeSpan timeout,Action<string> log)
    {
        var psi=new ProcessStartInfo(exe){UseShellExecute=false,RedirectStandardOutput=true,RedirectStandardError=true,CreateNoWindow=true,WorkingDirectory=Path.GetDirectoryName(exe)!};
        foreach(var a in args) psi.ArgumentList.Add(a);
        using var process=new Process{StartInfo=psi}; var output=new System.Text.StringBuilder(); var gate=new object();
        void Receive(string? s){if(s==null)return; lock(gate){if(output.Length<1024*1024)output.AppendLine(s);} log(s);}
        process.OutputDataReceived+=(_,e)=>Receive(e.Data); process.ErrorDataReceived+=(_,e)=>Receive(e.Data);
        if(!process.Start())throw new InvalidOperationException("Could not launch esptool.");
        process.BeginOutputReadLine();process.BeginErrorReadLine();using var cts=new CancellationTokenSource(timeout);
        try{await process.WaitForExitAsync(cts.Token);process.WaitForExit();}
        catch(OperationCanceledException){try{process.Kill(entireProcessTree:true);}catch(InvalidOperationException){} await process.WaitForExitAsync();throw new TimeoutException("esptool timed out. If writing began, flash may be incomplete; keep the device isolated and retry only after checking the log.");}
        if(process.ExitCode!=0)throw new InvalidOperationException($"esptool failed (exit {process.ExitCode}). See log.");
        lock(gate)return output.ToString();
    }
}
