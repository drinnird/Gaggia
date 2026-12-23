using System.Buffers.Binary;
using System.IO.Ports;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Text;
using System.Text.Json;
namespace Gaggia.Flasher;
internal static class OperationalProvisioning
{
    internal static byte[] BuildIdentity(byte[] cert,byte[] key,byte[] ssid,byte[] wifi,byte[] owner)
    {
        FirmwarePackage.Require(cert.Length is >0 and <=4096&&key.Length is >0 and <=1024&&ssid.Length is >0 and <=32&&wifi.Length is >=8 and <=63&&owner.Length is >=15 and <=128&&!ssid.Contains((byte)0)&&!wifi.Contains((byte)0)&&!owner.Contains((byte)0),"Invalid Wi-Fi or owner credential length.");
        var result=new byte[5299];result[0]=(byte)'G';result[1]=(byte)'C';result[2]=(byte)'F';result[3]=1;result[4]=(byte)ssid.Length;result[5]=(byte)wifi.Length;
        BinaryPrimitives.WriteUInt16LittleEndian(result.AsSpan(6),(ushort)cert.Length);BinaryPrimitives.WriteUInt16LittleEndian(result.AsSpan(8),(ushort)key.Length);
        ssid.CopyTo(result,12);wifi.CopyTo(result,44);cert.CopyTo(result,107);key.CopyTo(result,4203);
        BinaryPrimitives.WriteUInt32LittleEndian(result.AsSpan(5227),1);BinaryPrimitives.WriteUInt32LittleEndian(result.AsSpan(5231),600000);
        RandomNumberGenerator.Fill(result.AsSpan(5235,32));Rfc2898DeriveBytes.Pbkdf2(owner,result.AsSpan(5235,32),result.AsSpan(5267,32),600000,HashAlgorithmName.SHA256);return result;
    }
    private static string Receive(SerialPort port,string cmd,int seconds=25)
    {
        port.Write(cmd+"\n");var until=DateTime.UtcNow.AddSeconds(seconds);
        while(DateTime.UtcNow<until){string line;try{line=port.ReadLine();}catch(TimeoutException){continue;}
            try{using var doc=JsonDocument.Parse(line);if(doc.RootElement.ValueKind!=JsonValueKind.Object||!doc.RootElement.TryGetProperty("local_import",out var receipt))continue;return receipt.GetString()??"";}
            catch(JsonException){continue;}}
        throw new TimeoutException("No Wi-Fi setup receipt. Check the COM port and firmware; close other serial monitors. For older firmware, upgrade first. If storage is corrupt, use Erase entire flash and reinstall.");
    }
    private static string Probe(SerialPort port)
    {
        try{return Receive(port,"LOCAL WIFI STATUS",3);}
        catch(TimeoutException){
            // Usual ESP32 USB-UART reset wiring. On boards without auto-reset,
            // the operator may tap EN while the status probes are repeated.
            port.DtrEnable=false;port.RtsEnable=true;Thread.Sleep(120);port.RtsEnable=false;
            var until=DateTime.UtcNow.AddSeconds(20);
            while(DateTime.UtcNow<until){try{return Receive(port,"LOCAL WIFI STATUS",2);}catch(TimeoutException){}}
            throw new TimeoutException("No Wi-Fi setup receipt. Check the COM port and tap EN/RESET during setup. Older firmware may need an update; corrupt storage may need a full-flash erase and reinstall.");
        }
    }
    private static void Send(SerialPort port,string cmd,string expected)=>FirmwarePackage.Require(Receive(port,cmd)==expected,"Device rejected Wi-Fi setup command. See serial monitor for device state.");
    internal static void Configure(string com,string name,string wifiPassword)
    {
        byte[] ssid=Encoding.UTF8.GetBytes(name),wifi=Encoding.UTF8.GetBytes(wifiPassword);byte[]? key=null,payload=null,owner=null;
        try{
            FirmwarePackage.Require(ssid.Length is >0 and <=32&&wifi.Length is >=8 and <=63&&!ssid.Any(b=>b<32||b==127)&&!wifi.Any(b=>b<32||b>126),"Enter a 1-32 byte SSID and 8-63 printable ASCII Wi-Fi password.");
            using var port=new SerialPort(com,115200,Parity.None,8,StopBits.One){DtrEnable=false,RtsEnable=false,Handshake=Handshake.None,ReadTimeout=1000,WriteTimeout=5000};port.Open();Thread.Sleep(1500);port.DiscardInBuffer();
            var state=Probe(port);
            if(state=="wifi_ready") {Send(port,"LOCAL WIFI "+Convert.ToHexString(ssid)+" "+Convert.ToHexString(wifi),"wifi_saved");return;}
            FirmwarePackage.Require(state=="setup_waiting","Device is not in disconnected setup mode.");
            // Retain compatibility with the existing enrollment record, but no user-facing owner credential or certificate file is needed for HTTP.
            owner=Encoding.ASCII.GetBytes(Convert.ToHexString(RandomNumberGenerator.GetBytes(32)));
            using var ec=ECDsa.Create(ECCurve.NamedCurves.nistP256);var req=new CertificateRequest("CN=gaggia.local",ec,HashAlgorithmName.SHA256);var san=new SubjectAlternativeNameBuilder();san.AddDnsName("gaggia.local");req.CertificateExtensions.Add(san.Build());
            req.CertificateExtensions.Add(new X509BasicConstraintsExtension(false,false,0,true));req.CertificateExtensions.Add(new X509KeyUsageExtension(X509KeyUsageFlags.DigitalSignature,true));var usages=new OidCollection{new Oid("1.3.6.1.5.5.7.3.1")};req.CertificateExtensions.Add(new X509EnhancedKeyUsageExtension(usages,false));
            using var certificate=req.CreateSelfSigned(DateTimeOffset.UtcNow.AddMinutes(-5),DateTimeOffset.UtcNow.AddYears(1));var cert=certificate.Export(X509ContentType.Cert);key=ec.ExportECPrivateKey();payload=BuildIdentity(cert,key,ssid,wifi,owner);
            Send(port,"LOCAL FS STATUS","filesystem_ready");Send(port,"LOCAL IDENTITY","ready");try{for(int i=0;i<payload.Length;i+=72)Send(port,"LOCAL DATA "+Convert.ToHexString(payload.AsSpan(i,Math.Min(72,payload.Length-i))),"chunk");Send(port,"LOCAL COMMIT","imported_not_qualified");}catch{try{Send(port,"LOCAL CANCEL","cancelled");}catch{}throw;}
            Send(port,"LOCAL REBOOT","rebooting");
        }finally{CryptographicOperations.ZeroMemory(wifi);if(owner!=null)CryptographicOperations.ZeroMemory(owner);if(key!=null)CryptographicOperations.ZeroMemory(key);if(payload!=null)CryptographicOperations.ZeroMemory(payload);}
    }
}
