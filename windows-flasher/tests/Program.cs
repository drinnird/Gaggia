using System.IO.Compression;
using System.Text;
using System.Text.Json.Nodes;
using Gaggia.Flasher;
int checks=0;
void Assert(bool value,string name){if(!value)throw new Exception("FAIL: "+name);Console.WriteLine("PASS: "+name);checks++;}
void Reject(Action fn,string name){try{fn();}catch(Exception e) when(e is InvalidDataException or System.Text.Json.JsonException or KeyNotFoundException or InvalidOperationException or ArgumentException){Assert(true,name);return;}throw new Exception("Accepted: "+name);}
byte[] zip=File.ReadAllBytes(args[0]);var pkg=FirmwarePackage.Load(zip);
Assert(pkg.Parts.Length==4,"real verified fixture");Assert(pkg.Run=="50245194173-1","actual run");
string checksum=FirmwarePackage.Sha(zip)+"  "+FirmwarePackage.AssetName+"\n";
Assert(FirmwarePackage.Load(zip,checksum,"gaggia-wp53-passive-50245194173-1").Parts.Length==4,"release ZIP checksum and tag");
Reject(()=>FirmwarePackage.Load(zip,new string('0',64)+"  "+FirmwarePackage.AssetName),"bad sidecar");Reject(()=>FirmwarePackage.Load(zip,checksum,"gaggia-wp53-passive-99-1"),"wrong release identity");
byte[] Change(string name,Func<byte[],byte[]> transform,string? extra=null){using var src=new ZipArchive(new MemoryStream(zip),ZipArchiveMode.Read);using var ms=new MemoryStream();using(var dst=new ZipArchive(ms,ZipArchiveMode.Create,true)){foreach(var e in src.Entries){using var s=e.Open();using var outstream=dst.CreateEntry(e.FullName).Open();var b=FirmwarePackage.BoundedRead(s,4*1024*1024);outstream.Write(e.FullName==name?transform(b):b);}if(extra!=null){using var e=dst.CreateEntry(extra).Open();e.WriteByte(1);}}return ms.ToArray();}
byte[] Manifest(Action<JsonObject> edit)=>Change("manifest.json",b=>{var j=JsonNode.Parse(b)!.AsObject();edit(j);return Encoding.UTF8.GetBytes(j.ToJsonString());});
Reject(()=>FirmwarePackage.Load(Manifest(j=>j["machine_firmware"]=true)),"machine firmware");Reject(()=>FirmwarePackage.Load(Manifest(j=>j["automatic_erase"]=true)),"automatic erase");Reject(()=>FirmwarePackage.Load(Manifest(j=>j["requires_isolated_usb_module"]=false)),"isolation absent");Reject(()=>FirmwarePackage.Load(Manifest(j=>j["chip"]="esp32s3")),"wrong chip");Reject(()=>FirmwarePackage.Load(Manifest(j=>j["flash_size_bytes"]=8388608)),"wrong flash size");Reject(()=>FirmwarePackage.Load(Manifest(j=>j["parts"]![0]!["offset"]=0)),"wrong offset");Reject(()=>FirmwarePackage.Load(Manifest(j=>j["partitions"]![0]!["offset"]=0)),"partition metadata mismatch");Reject(()=>FirmwarePackage.Load(Change("firmware.bin",b=>{b[100]^=1;return b;})),"corrupted firmware");Reject(()=>FirmwarePackage.Load(Change("README.txt",b=>b,"../outside.exe")),"path traversal");Reject(()=>FirmwarePackage.Load(Change("README.txt",b=>b,"manifest.json")),"duplicate entry");Reject(()=>FirmwarePackage.Load(Change("manifest.json",b=>Encoding.UTF8.GetBytes(Encoding.UTF8.GetString(b).Replace("\"schema_version\": 1","\"schema_version\": 1, \"schema_version\": 1")))),"duplicate JSON key");
var command=FlashTool.WriteArgs("COM12",115200,pkg,@"C:\Some Folder\images");Assert(command.Contains("0x1000")&&command.Contains("0x8000")&&command.Contains("0xe000")&&command.Contains("0x10000")&&!command.Contains("erase_flash")&&!command.Contains("--force"),"exact write addresses without erase or force");Assert(command.Contains(Path.Combine(@"C:\Some Folder\images","firmware.bin")),"space-safe argument");Reject(()=>FlashTool.WriteArgs("COM1 & evil",115200,pkg,"x"),"port injection");
string dev="Chip is ESP32-D0WD-V3 (revision v3.1)\r\nMAC: aa:bb:cc:dd:ee:ff\r\nDetected flash size: 4MB\r\n";Assert(FlashTool.CheckDevice(dev)=="aa:bb:cc:dd:ee:ff","device detection");Reject(()=>FlashTool.CheckDevice(dev.Replace("4MB","8MB")),"physical size mismatch");Reject(()=>FlashTool.CheckDevice(dev.Replace("ESP32-D0WD-V3","ESP32-S3")),"physical chip mismatch");
string write=dev+string.Concat(Enumerable.Repeat("Hash of data verified.\r\n",4));FlashTool.CheckWrite(write,"aa:bb:cc:dd:ee:ff");Assert(true,"four verification responses");Reject(()=>FlashTool.CheckWrite(dev,"aa:bb:cc:dd:ee:ff"),"missing verification");Reject(()=>FlashTool.CheckWrite(write,"aa:bb:cc:dd:ee:00"),"different MAC");
// Generated synthetic, deliberately non-flashable WP54 package fixture. No
// actual WP54 binary is embedded or authorized by these offline tests.
byte[] runtimeApp = new byte[24]; runtimeApp[0]=0xe9;runtimeApp[1]=1;runtimeApp[2]=2;runtimeApp[3]=0x20;
runtimeApp=runtimeApp.Concat(Encoding.ASCII.GetBytes("GAGGIA WP54 RUNTIME USB BENCH - MACHINE DISCONNECTED | NON-FLASHABLE TEST FIXTURE")).ToArray();
string commit=new string('1',40),run="12345",attempt="1",tag="gaggia-wp54-validated-12345-1",diag="Gaggia-diagnostics-12345-1.zip",diagHash=new string('2',64);
byte[] RuntimeZip(Action<JsonObject>? edit=null,Action<JsonObject>? changeEvidence=null,string? extra=null)
{
    using var src=new ZipArchive(new MemoryStream(zip),ZipArchiveMode.Read);using var ms=new MemoryStream();
    using(var dst=new ZipArchive(ms,ZipArchiveMode.Create,true))
    {
        foreach(var e in src.Entries)
        {
            using var input=e.Open();byte[] b=FirmwarePackage.BoundedRead(input,4*1024*1024);
            if(e.FullName=="manifest.json")
            {
                var m=JsonNode.Parse(b)!.AsObject();m["kind"]="runtime-usb-bench";m["name"]="WP54 synthetic test";m["source_commit"]=commit;m["github_run_id"]=run;m["github_run_attempt"]=attempt;m["synthetic_only"]=true;
                var app=m["parts"]!.AsArray().Single(x=>x!["path"]!.GetValue<string>()=="firmware.bin")!;app["bytes"]=runtimeApp.Length;app["sha256"]=FirmwarePackage.Sha(runtimeApp);edit?.Invoke(m);b=Encoding.UTF8.GetBytes(m.ToJsonString());
            }
            else if(e.FullName=="composition-evidence.json")
            {
                var ev=new JsonObject{["forced_anchors"]=0,["hardware_qualification"]=false,["synthetic_only"]=true,["machine_driver_symbols"]=0,["project_machine_driver_sources"]=0,["runtime_tasks"]=2,["synthetic_controller_headers"]=25,["binary_bytes"]=runtimeApp.Length,["binary_sha256"]=FirmwarePackage.Sha(runtimeApp),["translation_units"]=new JsonArray(JsonValue.Create("src/main.cpp"))};changeEvidence?.Invoke(ev);b=Encoding.UTF8.GetBytes(ev.ToJsonString());
            }
            else if(e.FullName=="firmware.bin")b=runtimeApp;
            using var output=dst.CreateEntry(e.FullName).Open();output.Write(b);
        }
        if(extra!=null){using var output=dst.CreateEntry(extra).Open();output.WriteByte(0);}
    }
    return ms.ToArray();
}
byte[] GateBytes(byte[] z,Action<JsonObject>? edit=null)
{
    var g=new JsonObject{["schema_version"]=1,["kind"]="gaggia-wp54-validated-runtime",["repository"]="drinnird/Gaggia",["branch"]="esp32-firmware",["commit"]=commit,["run_id"]=run,["run_attempt"]=attempt,["tag"]=tag,["overall"]="PASS",["mandatory_stages"]=71,["firmware_asset"]=FirmwarePackage.RuntimeAssetName,["firmware_sha256"]=FirmwarePackage.Sha(z),["firmware_bytes"]=z.Length,["diagnostics_asset"]=diag,["diagnostics_sha256"]=diagHash,["machine_firmware"]=false,["hardware_qualified"]=false,["requires_isolated_usb_module"]=true};edit?.Invoke(g);return Encoding.UTF8.GetBytes(g.ToJsonString());
}
RuntimeProof TestProof(byte[] z,Action<JsonObject>? edit=null)=>ReleaseClient.ParseGate(GateBytes(z,edit),tag,FirmwarePackage.Sha(z),z.Length,diag,diagHash);
var rz=RuntimeZip();var rp=TestProof(rz);string rs=FirmwarePackage.Sha(rz)+"  "+FirmwarePackage.RuntimeAssetName+"\n";
Assert(FirmwarePackage.Identify(rz).Runtime&&FirmwarePackage.Identify(rz).Tag==tag,"WP54 identity and validated release tag");
Assert(FirmwarePackage.Load(rz,rs,tag,rp).Parts.Length==4,"synthetic WP54 structure with independent test proof");
Reject(()=>FirmwarePackage.Load(rz),"WP54 offline self-authorization");
Reject(()=>FirmwarePackage.Load(rz,rs,"gaggia-wp54-runtime-12345-1",rp),"older ungated WP54 tag");
Reject(()=>FirmwarePackage.Load(rz,rs,tag,rp with {ZipHash=new string('0',64)}),"wrong independently supplied ZIP digest");
Reject(()=>FirmwarePackage.Load(rz,rs,tag,rp with {Commit=new string('0',40)}),"wrong independently supplied source commit");
Reject(()=>TestProof(rz,g=>g["mandatory_stages"]=70),"incomplete cumulative gate");
Reject(()=>TestProof(rz,g=>g["overall"]="FAIL"),"failed gate");
Reject(()=>TestProof(rz,g=>g["repository"]="another/repo"),"wrong gate repository");
Reject(()=>TestProof(rz,g=>g["diagnostics_sha256"]=new string('0',64)),"wrong diagnostics digest");
Reject(()=>TestProof(rz,g=>g["firmware_sha256"]=new string('0',64)),"wrong firmware digest in gate");
foreach(var z in new[]{RuntimeZip(m=>m["machine_firmware"]=true),RuntimeZip(m=>m["synthetic_only"]=false),RuntimeZip(m=>m["parts"]![3]!["offset"]=0),RuntimeZip(changeEvidence:e=>e["machine_driver_symbols"]=1),RuntimeZip(extra:"nested/firmware.bin"),RuntimeZip(extra:"outer.zip")})
    Reject(()=>FirmwarePackage.Load(z,proof:TestProof(z)),"runtime safety/layout rejected");
Assert(ReleaseClient.IsRuntimeTag(tag)&&!ReleaseClient.IsRuntimeTag("gaggia-wp54-runtime-12345-1")&&!ReleaseClient.IsRuntimeTag("../../evil"),"release discovery filter");
var text=new SerialText();Assert(text.Feed("hello\nworld\r")=="hello\r\nworld"&&text.Feed("\nnext\r")=="\r\nnext"&&text.Feed("end")=="\r\nend"&&text.Flush()=="","serial CR/LF chunk normalization");
Assert(text.Feed("discard\r")=="discard","clear log pending CR setup");text.Reset();Assert(text.Feed("fresh")=="fresh"&&text.Flush()=="","clear log resets pending newline");

Assert(ReleaseClient.VersionFromName("Gaggia WP55.1 Network Runtime USB Bench")=="WP55.1","historical minor version label");
Assert(ReleaseClient.VersionFromName("WP60 RC1 verified runtime")=="WP60 RC1","candidate label");
var pacific=TimeZoneInfo.FindSystemTimeZoneById("Pacific Standard Time");
Assert(ReleaseClient.LocalTimestamp(ReleaseClient.ParseTimestamp("2026-12-18T20:00:00Z")!.Value,pacific).Contains("12:00 PM UTC-08:00"),"winter local build timestamp");
Assert(ReleaseClient.LocalTimestamp(ReleaseClient.ParseTimestamp("2026-07-18T20:00:00Z")!.Value,pacific).Contains("1:00 PM UTC-07:00"),"summer local build timestamp");
Assert(ReleaseClient.ParseTimestamp("2026-12-18T20:00:00")==null,"reject timezone-free timestamp");
Reject(()=>TestProof(rz,g=>g["development_revision"]=60),"new revision missing identity");
var modern=TestProof(rz,g=>{g["development_revision"]=60;g["release_protocol"]="wp54-runtime-v1";g["firmware_version"]="WP60 RC1";g["build_completed_utc"]="2026-12-18T20:00:00+00:00";});
Assert(modern.Revision==60&&modern.Version=="WP60 RC1"&&modern.BuildTime.HasValue,"verified modern identity");
Reject(()=>FirmwarePackage.Load(rz,rs,tag,modern),"modern gate cannot authorize older composition");

runtimeApp=runtimeApp.Concat(Encoding.ASCII.GetBytes(" WP60 RC1 DEVICE REGRESSION SUMMARY")).ToArray();
const string builtUtc="2026-12-18T20:00:00+00:00";
byte[] ModernZip(int tasks=3,string version="WP60 RC1",string stamp=builtUtc)=>RuntimeZip(m=>{m["development_revision"]=60;m["release_protocol"]="wp54-runtime-v1";m["firmware_version"]=version;m["build_completed_utc"]=stamp;},e=>{e["development_revision"]=60;e["runtime_tasks"]=tasks;e["build_completed_utc"]=builtUtc;});
RuntimeProof ModernProof(byte[] z)=>TestProof(z,g=>{g["development_revision"]=60;g["release_protocol"]="wp54-runtime-v1";g["firmware_version"]="WP60 RC1";g["build_completed_utc"]=builtUtc;});
var mz=ModernZip();Assert(FirmwarePackage.Load(mz,proof:ModernProof(mz)).Label.StartsWith("WP60 RC1 verified"),"modern three-task version verified");
foreach(var bad in new[]{ModernZip(2),ModernZip(version:"WP60 RC2"),ModernZip(stamp:"2026-12-18T21:00:00+00:00")})Reject(()=>FirmwarePackage.Load(bad,proof:ModernProof(bad)),"modern gate rejects task or identity mismatch");
// Reviewed RC8.4.2 diagnostics, not a flashable firmware fixture.
Assert(ReleaseClient.VersionFromName("WP60 RC8.4.2 isolated web candidate")=="WP60 RC8.4.2","dotted RC version label");
Assert(ReleaseClient.VersionFromName("WP60 RC8.4.2.3")!="WP60 RC8.4.2.3","reject unsupported extra RC component");
var dotted=TestProof(rz,g=>{g["development_revision"]=60;g["release_protocol"]="wp54-runtime-v1";g["firmware_version"]="WP60 RC8.4.2";g["build_completed_utc"]=builtUtc;});
Assert(dotted.Version=="WP60 RC8.4.2","dotted runtime gate version");
byte[] webEvidence=File.ReadAllBytes(Path.Combine(Path.GetDirectoryName(args[0])!,"RC842-web-inspection.json"));
FirmwarePackage.ValidateWebEvidence(webEvidence);Assert(true,"reviewed web inspection evidence");
var corruptEvidence=(byte[])webEvidence.Clone();corruptEvidence[0]^=1;
Reject(()=>FirmwarePackage.ValidateWebEvidence(corruptEvidence),"modified web evidence");
var webZip=Manifest(m=>{m["kind"]="isolated-web-usb-candidate";m["source_commit"]=FirmwarePackage.WebCommit;m["github_run_id"]="50440995107";m["github_run_attempt"]="1";});
var webId=FirmwarePackage.Identify(webZip);Assert(webId.Web&&!webId.Runtime&&webId.Tag==FirmwarePackage.WebTag&&webId.Asset==FirmwarePackage.WebAssetName,"separate web package identity");
Reject(()=>FirmwarePackage.Load(webZip),"web package cannot authorize itself offline");
var wp=new WebProof(FirmwarePackage.WebTag,FirmwarePackage.WebCommit,FirmwarePackage.Sha(webZip),webZip.Length,diagHash,FirmwarePackage.WebEvidenceHash);
FirmwarePackage.ValidateWebProof(wp,webId.Tag,webId.Commit,webZip.Length,FirmwarePackage.Sha(webZip));Assert(true,"web proof identity");
Reject(()=>FirmwarePackage.ValidateWebProof(wp with { EvidenceHash=new string('0',64)},webId.Tag,webId.Commit,webZip.Length,FirmwarePackage.Sha(webZip)),"web proof wrong evidence");
Reject(()=>FirmwarePackage.ValidateWebProof(wp,"gaggia-wp54-validated-99-1",webId.Commit,webZip.Length,FirmwarePackage.Sha(webZip)),"web proof unreviewed run");
Reject(()=>FirmwarePackage.ValidateWebProof(wp,webId.Tag,webId.Commit,webZip.Length,new string('0',64)),"web proof wrong ZIP");
Reject(()=>FirmwarePackage.Load(webZip,FirmwarePackage.Sha(webZip)+"  "+FirmwarePackage.WebAssetName+"\n",webId.Tag,webProof:wp),"legacy binary mislabeled web rejected");
Console.WriteLine($"{checks} checks passed. No device access.");

var preserveCommand=FlashTool.WriteArgs("COM12",115200,pkg,"images",true);
Assert(!preserveCommand.Contains("0x1000")&&!preserveCommand.Contains("0x8000")&&preserveCommand.Contains("0xe000")&&preserveCommand.Contains("0x10000"),"preserve exact writes");
foreach(var part in pkg.Parts.Where(x=>x.Name is "bootloader.bin" or "partitions.bin")){FlashTool.CheckPreserveRegion(part,part.Data);var bad=(byte[])part.Data.Clone();bad[0]^=1;Reject(()=>FlashTool.CheckPreserveRegion(part,bad),"preserve mismatch");}
FlashTool.CheckWrite(dev+string.Concat(Enumerable.Repeat("Hash of data verified.\r\n",2)),"aa:bb:cc:dd:ee:ff",2);
var nextEvidence=File.ReadAllBytes(Path.Combine(Path.GetDirectoryName(args[0])!,"RC843-source-review-test-only.json"));
var nextResult=FirmwarePackage.ValidateNextWebEvidence(nextEvidence,"gaggia-wp54-validated-123-1",new string('1',40));
Assert(nextResult.Hash==new string('2',64)&&nextResult.Bytes==1000000,"RC8.4.3 reviewed source pin and inspected binary identity");
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(nextEvidence,"gaggia-wp54-validated-124-1",new string('1',40)),"next web wrong run");
var changedNext=JsonNode.Parse(nextEvidence)!.AsObject();changedNext["source_sha256"]!.AsObject()["isolated_web/src/main.cpp"]=new string('0',64);
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(Encoding.UTF8.GetBytes(changedNext.ToJsonString()),"gaggia-wp54-validated-123-1",new string('1',40)),"next web changed dependency closure");

var dualEvidence=File.ReadAllBytes(Path.Combine(Path.GetDirectoryName(args[0])!,"RC844-source-review-test-only.json"));
var dualResult=FirmwarePackage.ValidateNextWebEvidence(dualEvidence,"gaggia-wp54-validated-123-1",new string('1',40),"WP60 RC8.4.4");
Assert(dualResult.Hash==new string('2',64)&&dualResult.Bytes==1000000,"RC8.4.4 source pin and inspected binary fixture");
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(dualEvidence,"gaggia-wp54-validated-123-1",new string('1',40),"WP60 RC8.4.3"),"cross-version source pin rejection");
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(nextEvidence,"gaggia-wp54-validated-123-1",new string('1',40),"WP60 RC8.4.4"),"old source cannot authorize RC8.4.4");
Assert(FirmwarePackage.WebAssetForTag("gaggia-wp54-validated-123-1","WP60 RC8.4.4")==FirmwarePackage.WebDualAssetName,"distinct dual protocol asset");
Reject(()=>FirmwarePackage.WebAssetForTag("gaggia-wp54-validated-123-1","WP60 RC8.4.5"),"unreviewed release version rejected");

var rc9Evidence=File.ReadAllBytes(Path.Combine(Path.GetDirectoryName(args[0])!,"RC90-source-review-test-only.json"));
var rc9Result=FirmwarePackage.ValidateNextWebEvidence(rc9Evidence,"gaggia-wp54-validated-123-1",new string('1',40),"WP60 RC9.0");
Assert(rc9Result.Hash==new string('2',64)&&rc9Result.Bytes==1000000,"RC9.0 reviewed source pin and synthetic inspected binary fixture");
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(rc9Evidence,"gaggia-wp54-validated-123-1",new string('1',40),"WP60 RC8.4.4"),"RC9.0 cannot authorize RC8.4.4");
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(dualEvidence,"gaggia-wp54-validated-123-1",new string('1',40),"WP60 RC9.0"),"RC8.4.4 cannot authorize RC9.0");
Assert(FirmwarePackage.WebAssetForTag("gaggia-wp54-validated-123-1","WP60 RC9.0")==FirmwarePackage.WebRc9AssetName,"RC9.0 distinct asset");

// Source-review evidence only; synthetic binary hashes cannot authorize a device image.
var rc10Evidence=File.ReadAllBytes(Path.Combine(Path.GetDirectoryName(args[0])!,"RC10-integrated-source-review-test-only.json"));
var rc10Version=FirmwarePackage.WebRc10Version;
var rc10Result=FirmwarePackage.ValidateNextWebEvidence(rc10Evidence,"gaggia-wp54-validated-123-1",new string('1',40),rc10Version);
Assert(rc10Result.Hash==new string('2',64)&&rc10Result.Bytes==1000000,"RC10 exact source pin and inspected binary fixture");
Assert(FirmwarePackage.WebAssetForTag("gaggia-wp54-validated-123-1",rc10Version)==FirmwarePackage.WebRc10AssetName,"RC10 distinct asset");
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(rc10Evidence,"gaggia-wp54-validated-123-1",new string('1',40),"WP60 RC9.0"),"RC10 cannot authorize RC9.0");
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(rc9Evidence,"gaggia-wp54-validated-123-1",new string('1',40),rc10Version),"RC9.0 cannot authorize RC10");
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(rc10Evidence,"gaggia-wp54-validated-123-2",new string('1',40),rc10Version),"RC10 wrong run attempt");
var alteredRc10=JsonNode.Parse(rc10Evidence)!.AsObject();alteredRc10["source_sha256"]!.AsObject()["target/DashboardAsset.h"]=new string('0',64);
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(Encoding.UTF8.GetBytes(alteredRc10.ToJsonString()),"gaggia-wp54-validated-123-1",new string('1',40),rc10Version),"RC10 changed source dependency");
var physicalRc10=JsonNode.Parse(rc10Evidence)!.AsObject();physicalRc10["physical_authority"]=true;
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(Encoding.UTF8.GetBytes(physicalRc10.ToJsonString()),"gaggia-wp54-validated-123-1",new string('1',40),rc10Version),"RC10 physical authority rejected");
Console.WriteLine($"{checks} total checks passed. No device access.");
