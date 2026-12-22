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
    private static void Send(SerialPort port,string cmd,string expected)
    {
        port.Write(cmd+"\n");var until=DateTime.UtcNow.AddSeconds(25);
        while(DateTime.UtcNow<until){string line;try{line=port.ReadLine();}catch(TimeoutException){continue;}
            try{using var doc=JsonDocument.Parse(line);if(doc.RootElement.ValueKind!=JsonValueKind.Object||!doc.RootElement.TryGetProperty("local_import",out var receipt))continue;
                FirmwarePackage.Require(receipt.GetString()==expected,"Device rejected local setup command. Existing identity and data have not been erased.");return;
            }catch(JsonException){continue;}}
        throw new TimeoutException("No setup receipt. Check COM port, firmware and disconnected first-boot state.");
    }
    internal static void Provision(string com,string name,string wifiPassword,string ownerPassword,string certPath)
    {
        byte[] ssid=Encoding.UTF8.GetBytes(name),wifi=Encoding.UTF8.GetBytes(wifiPassword),owner=Encoding.UTF8.GetBytes(ownerPassword);byte[]? key=null,payload=null;
        try{
            using var ec=ECDsa.Create(ECCurve.NamedCurves.nistP256);var req=new CertificateRequest("CN=gaggia.local",ec,HashAlgorithmName.SHA256);var san=new SubjectAlternativeNameBuilder();san.AddDnsName("gaggia.local");req.CertificateExtensions.Add(san.Build());
            req.CertificateExtensions.Add(new X509BasicConstraintsExtension(false,false,0,true));req.CertificateExtensions.Add(new X509KeyUsageExtension(X509KeyUsageFlags.DigitalSignature,true));var usages=new OidCollection{new Oid("1.3.6.1.5.5.7.3.1")};req.CertificateExtensions.Add(new X509EnhancedKeyUsageExtension(usages,false));
            using var certificate=req.CreateSelfSigned(DateTimeOffset.UtcNow.AddMinutes(-5),DateTimeOffset.UtcNow.AddYears(1));var cert=certificate.Export(X509ContentType.Cert);key=ec.ExportECPrivateKey();payload=BuildIdentity(cert,key,ssid,wifi,owner);
            using var port=new SerialPort(com,115200,Parity.None,8,StopBits.One){DtrEnable=false,RtsEnable=false,Handshake=Handshake.None,ReadTimeout=1000,WriteTimeout=5000};port.Open();Thread.Sleep(1500);port.DiscardInBuffer();
            Send(port,"LOCAL SETUP STATUS","setup_waiting");Send(port,"LOCAL FS STATUS","filesystem_ready");
            // Save public trust anchor before transferring identity. Do not overwrite.
            using(var output=new FileStream(certPath,FileMode.CreateNew,FileAccess.Write)){output.Write(cert);}
            Send(port,"LOCAL IDENTITY","ready");try{for(int i=0;i<payload.Length;i+=72)Send(port,"LOCAL DATA "+Convert.ToHexString(payload.AsSpan(i,Math.Min(72,payload.Length-i))),"chunk");Send(port,"LOCAL COMMIT","imported_not_qualified");}catch{try{Send(port,"LOCAL CANCEL","cancelled");}catch{}throw;}
            Send(port,"LOCAL REBOOT","rebooting");
        }finally{CryptographicOperations.ZeroMemory(wifi);CryptographicOperations.ZeroMemory(owner);if(key!=null)CryptographicOperations.ZeroMemory(key);if(payload!=null)CryptographicOperations.ZeroMemory(payload);}
    }
}
