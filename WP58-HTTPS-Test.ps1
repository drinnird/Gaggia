# WP58 optional pinned HTTPS test; choose a fresh serial log from this boot.
# This connects only to the ESP32 AP's fixed local address. No trust-store changes.
param(
    [string]$SerialLog,
    [ValidateRange(30,900)][int]$Seconds=300,
    [ValidateRange(0,300)][int]$BaselineSeconds=0,
    [string]$OutFile=('WP58-https-'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'.txt')
)
$ErrorActionPreference='Stop'
if(!$SerialLog){
    Add-Type -AssemblyName System.Windows.Forms
    $dialog=New-Object System.Windows.Forms.OpenFileDialog
    $dialog.Title='Select the WP58 flasher serial log from the current boot'
    $dialog.Filter='Text log (*.txt)|*.txt|All files (*.*)|*.*'
    if($dialog.ShowDialog() -ne [System.Windows.Forms.DialogResult]::OK){return}
    $SerialLog=$dialog.FileName
    $dialog.Dispose()
}
$bootLines=@(Get-Content -LiteralPath $SerialLog | Where-Object {$_ -match '^WP58_AP ssid=Gaggia-WP58-USB open=1 .*cert_sha256=[0-9a-fA-F]{64}\s*$'})
if($bootLines.Count -eq 0){throw 'No WP58 certificate identity in the serial log; save a log containing the current boot banner.'}
$CertificateSha256=[regex]::Match($bootLines[-1],'cert_sha256=([0-9a-fA-F]{64})').Groups[1].Value
# Fail closed on a stale or wrong pin. Never trust a network-supplied pin or change the trust store.

Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Net.Sockets;
using System.Net.Security;
using System.Security.Authentication;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Text;
public static class GaggiaWp58PinnedTest {
    public static string Get(string path, string pin) {
        if (path!="/" && path!="/bench.js" && path!="/api/v1/bench") throw new ArgumentException("Read-only route required");
        using (var client=new TcpClient()) {
            if(!client.ConnectAsync("192.168.4.1",443).Wait(4000)) throw new TimeoutException("TCP connection timeout");
            client.ReceiveTimeout=5000; client.SendTimeout=5000;
            using(var tls=new SslStream(client.GetStream(),false,delegate(object sender,X509Certificate cert,X509Chain chain,SslPolicyErrors errors) {
                if(cert==null)return false;
                using(var sha=SHA256.Create())return String.Equals(BitConverter.ToString(sha.ComputeHash(cert.GetRawCertData())).Replace("-",""),pin,StringComparison.OrdinalIgnoreCase);
            })) {
                tls.ReadTimeout=5000;tls.WriteTimeout=5000;
                tls.AuthenticateAsClient("192.168.4.1",new X509CertificateCollection(),SslProtocols.Tls12,false);
                byte[] req=Encoding.ASCII.GetBytes("GET "+path+" HTTP/1.1\r\nHost: 192.168.4.1\r\nConnection: close\r\n\r\n");tls.Write(req,0,req.Length);tls.Flush();
                using(var data=new MemoryStream()) {
                    byte[] buf=new byte[1024];int head=-1,length=-1;
                    for(;;) {
                        int n=tls.Read(buf,0,buf.Length);if(n<=0)throw new IOException("Incomplete response");
                        if(data.Length+n>8192)throw new IOException("Response too large");data.Write(buf,0,n);
                        byte[] bytes=data.ToArray();
                        if(head<0) {
                            string text=Encoding.ASCII.GetString(bytes);int pos=text.IndexOf("\r\n\r\n",StringComparison.Ordinal);
                            if(pos<0)continue;
                            string[] lines=text.Substring(0,pos).Split(new string[]{"\r\n"},StringSplitOptions.None);
                            if(lines[0]!="HTTP/1.1 200 OK")throw new IOException(lines[0]);
                            foreach(string line in lines)if(line.StartsWith("Content-Length: ",StringComparison.OrdinalIgnoreCase)) {
                                if(length>=0||!Int32.TryParse(line.Substring(16),out length)||length<0||length>4096)throw new IOException("Invalid content length");
                            }
                            if(length<0)throw new IOException("Missing content length");head=pos+4;
                        }
                        if(bytes.Length-head==length)return Encoding.UTF8.GetString(bytes,head,length);
                        if(bytes.Length-head>length)throw new IOException("Extra response bytes");
                    }
                }
            }
        }
    }
}
'@
$path=[IO.Path]::GetFullPath($OutFile)
if(Test-Path -LiteralPath $path){throw 'Output file already exists; choose another -OutFile to preserve prior evidence.'}
$page=[GaggiaWp58PinnedTest]::Get('/',$CertificateSha256)
$js=[GaggiaWp58PinnedTest]::Get('/bench.js',$CertificateSha256)
if(!$page.Contains('Gaggia WP58 network bench') -or !$js.Contains('/api/v1/bench')){throw 'Unexpected dashboard identity.'}
[IO.File]::WriteAllText($path,"WP58 pinned HTTPS load; UTC=$([DateTime]::UtcNow.ToString('o')); page and script verified`r`n")
if($BaselineSeconds -gt 0){
    Add-Content -LiteralPath $path -Value "BASELINE start; no requests for $BaselineSeconds seconds"
    Write-Host "Recording $BaselineSeconds seconds with the AP idle. Leave the serial monitor open; do not open the dashboard during this test."
    Start-Sleep -Seconds $BaselineSeconds
}
Add-Content -LiteralPath $path -Value "LOAD start; UTC=$([DateTime]::UtcNow.ToString('o'))"
$watch=[Diagnostics.Stopwatch]::StartNew();$ok=0;$errors=0
while($watch.Elapsed.TotalSeconds -lt $Seconds){
    try {
        $raw=[GaggiaWp58PinnedTest]::Get('/api/v1/bench',$CertificateSha256)
        $d=$raw | ConvertFrom-Json
        if($d.revision -ne 58 -or $d.synthetic_only -ne $true){throw 'Unexpected API identity.'}
        Add-Content -LiteralPath $path -Value ("OK elapsed_ms=$($watch.ElapsedMilliseconds) $raw");$ok++
    } catch {
        Add-Content -LiteralPath $path -Value ("ERROR elapsed_ms=$($watch.ElapsedMilliseconds) $($_.Exception.Message)");$errors++
    }
    Write-Progress -Activity 'WP58 pinned HTTPS load' -Status "Replies $ok; errors $errors" -PercentComplete ([Math]::Min(100,100*$watch.Elapsed.TotalSeconds/$Seconds))
    Start-Sleep -Milliseconds 500
}
Add-Content -LiteralPath $path -Value "SUMMARY replies=$ok errors=$errors"
Write-Host "Saved $path; replies=$ok errors=$errors"
if($ok -eq 0 -or $errors -gt 0){throw 'Network test did not pass; preserve both logs.'}
