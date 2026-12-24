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
foreach(var bad in new[]{ModernZip(0),ModernZip(version:"WP60 RC2"),ModernZip(stamp:"2026-12-18T21:00:00+00:00")})Reject(()=>FirmwarePackage.Load(bad,proof:ModernProof(bad)),"modern gate rejects task or identity mismatch");
// Reviewed RC8.4.2 diagnostics, not a flashable firmware fixture.
Assert(ReleaseClient.VersionFromName("WP60 RC8.4.2 isolated web candidate")=="WP60 RC8.4.2","dotted RC version label");
Assert(ReleaseClient.VersionFromName("WP60 RC8.4.2.3")!="WP60 RC8.4.2.3","reject unsupported extra RC component");
var dotted=TestProof(rz,g=>{g["development_revision"]=60;g["release_protocol"]="wp54-runtime-v1";g["firmware_version"]="WP60 RC8.4.2";g["build_completed_utc"]=builtUtc;});
Assert(dotted.Version=="WP60 RC8.4.2","dotted runtime gate version");
byte[] webEvidence=File.ReadAllBytes(Path.Combine(Path.GetDirectoryName(args[0])!,"RC842-web-inspection.json"));
var oldResult=FirmwarePackage.ValidateNextWebEvidence(webEvidence,"gaggia-wp54-validated-50440995107-1","298eedc7768c35ab040c9426f53a712a0bc2944a","WP60 RC8.4.2");
Assert(oldResult.Bytes==1053344,"historical evidence remains compatible without pinned hash");
var preserveCommand=FlashTool.WriteArgs("COM12",115200,pkg,"images",true);
Assert(!preserveCommand.Contains("0x1000")&&!preserveCommand.Contains("0x8000")&&preserveCommand.Contains("0xe000")&&preserveCommand.Contains("0x10000"),"preserve exact writes");
foreach(var part in pkg.Parts.Where(x=>x.Name is "bootloader.bin" or "partitions.bin")){FlashTool.CheckPreserveRegion(part,part.Data);var bad=(byte[])part.Data.Clone();bad[0]^=1;Reject(()=>FlashTool.CheckPreserveRegion(part,bad),"preserve mismatch");}
FlashTool.CheckWrite(dev+string.Concat(Enumerable.Repeat("Hash of data verified.\r\n",2)),"aa:bb:cc:dd:ee:ff",2);
// Source changes do not require a flasher update. The independently matched
// release evidence, image integrity, and actual partition ranges still matter.
var nextEvidence=File.ReadAllBytes(Path.Combine(Path.GetDirectoryName(args[0])!,"RC843-source-review-test-only.json"));
const string webTag="gaggia-wp54-validated-123-1", currentVersion="WP60 RC10-integrated", futureVersion="WP61 RC12.1-new-ui";
var webCommit=new string('1',40);
var nextResult=FirmwarePackage.ValidateNextWebEvidence(nextEvidence,webTag,webCommit,currentVersion);
Assert(nextResult.Hash==new string('2',64)&&nextResult.Bytes==1000000,"existing inspection evidence accepted without release pin");
Reject(()=>FirmwarePackage.ValidateNextWebEvidence(nextEvidence,"gaggia-wp54-validated-124-1",webCommit,currentVersion),"web wrong run");
var changedNext=JsonNode.Parse(nextEvidence)!.AsObject();changedNext["source_sha256"]!.AsObject()["isolated_web/src/main.cpp"]=new string('0',64);
for(int i=0;i<27;i++)changedNext["source_sha256"]!.AsObject()["new/file"+i+".h"]=new string('a',64);
var changedResult=FirmwarePackage.ValidateNextWebEvidence(Encoding.UTF8.GetBytes(changedNext.ToJsonString()),webTag,webCommit,futureVersion);
Assert(changedResult==nextResult,"different source closure and future version accepted");
Assert(FirmwarePackage.WebAssetForTag(webTag,currentVersion)=="Gaggia-WP60-RC10-integrated-Web-USB-Candidate.zip","RC10 integrated release asset");
Assert(FirmwarePackage.WebVersionFromAsset(FirmwarePackage.WebAssetForTag(webTag,futureVersion))==futureVersion,"future web release discovered dynamically");
Assert(FirmwarePackage.WebVersionFromAsset("../evil.zip")==null&&FirmwarePackage.WebVersionFromAsset("Gaggia-Web-USB-Candidate.zip")==null,"unrelated and malformed assets ignored");
Reject(()=>FirmwarePackage.WebAssetForTag(webTag,"../../evil"),"unsafe version rejected");
Assert(ReleaseClient.VersionFromName(currentVersion)==currentVersion,"suffix accepted in gate version parsing");
// Full synthetic current-style web package with a new source closure, using
// the real partition encoding and existing boot selection fixture. Not flashable.
byte[] WebZip(string version,Action<JsonObject>? edit=null,Action<JsonObject>? editEvidence=null,Action<byte[],JsonArray>? editTable=null,int appLength=1000000)
{
    var app=new byte[appLength];app[0]=0xe9;app[1]=1;app[2]=2;app[3]=0x20;
    Encoding.ASCII.GetBytes("GAGGIA "+version+" WEB USB CANDIDATE - MACHINE DISCONNECTED | USB-ONLY SYNTHETIC WEB TEST | NON-FLASHABLE FIXTURE").CopyTo(app,24);
    using var src=new ZipArchive(new MemoryStream(zip),ZipArchiveMode.Read);using var ms=new MemoryStream();
    byte[] Get(string name){using var input=src.GetEntry(name)!.Open();return FirmwarePackage.BoundedRead(input,4*1024*1024);}
    var m=JsonNode.Parse(Get("manifest.json"))!.AsObject();m["kind"]="isolated-web-usb-candidate";m["firmware_version"]=version;m["release_protocol"]="wp60-web-usb-candidate-v1";m["source_commit"]=webCommit;m["github_run_id"]="123";m["github_run_attempt"]="1";m["synthetic_only"]=true;
    var table=Get("partitions.bin");var partitions=m["partitions"]!.AsArray();
    void SetRange(int i,int offset,int size){partitions[i]!["offset"]=offset;partitions[i]!["size"]=size;System.Buffers.Binary.BinaryPrimitives.WriteInt32LittleEndian(table.AsSpan(i*32+4,4),offset);System.Buffers.Binary.BinaryPrimitives.WriteInt32LittleEndian(table.AsSpan(i*32+8,4),size);}
    SetRange(2,0x10000,0x1c0000);SetRange(3,0x1d0000,0x1c0000);SetRange(4,0x390000,0x60000);editTable?.Invoke(table,partitions);
    System.Security.Cryptography.MD5.HashData(table.AsSpan(0,192)).CopyTo(table,208);
    var data=new Dictionary<string,byte[]>{{"bootloader.bin",Get("bootloader.bin")},{"partitions.bin",table},{"boot_app0.bin",Get("boot_app0.bin")},{"firmware.bin",app}};
    foreach(var part in m["parts"]!.AsArray()){var bytes=data[part!["path"]!.GetValue<string>()];part["bytes"]=bytes.Length;part["sha256"]=FirmwarePackage.Sha(bytes);}
    var ev=JsonNode.Parse(changedNext.ToJsonString())!.AsObject();ev["firmware_sha256"]=FirmwarePackage.Sha(app);ev["partition_budget"]!["binary_bytes"]=app.Length;editEvidence?.Invoke(ev);edit?.Invoke(m);
    using(var dst=new ZipArchive(ms,ZipArchiveMode.Create,true)){
        foreach(var (name,bytes) in data){using var output=dst.CreateEntry(name).Open();output.Write(bytes);}
        foreach(var (name,text) in new[]{("manifest.json",m.ToJsonString()),("composition-evidence.json",ev.ToJsonString()),("README.txt","NON-FLASHABLE TEST FIXTURE")}){using var output=dst.CreateEntry(name).Open();output.Write(Encoding.UTF8.GetBytes(text));}
    }return ms.ToArray();
}
WebProof Proof(byte[] bytes,string version){using var z=new ZipArchive(new MemoryStream(bytes),ZipArchiveMode.Read);using var input=z.GetEntry("composition-evidence.json")!.Open();return new(webTag,webCommit,FirmwarePackage.Sha(bytes),bytes.Length,diagHash,FirmwarePackage.Sha(FirmwarePackage.BoundedRead(input,32768)),version);}
FirmwarePackage WebLoad(byte[] bytes,string version,WebProof? proof=null)=>FirmwarePackage.Load(bytes,FirmwarePackage.Sha(bytes)+"  "+FirmwarePackage.WebAssetForTag(webTag,version)+"\n",webTag,webProof:proof??Proof(bytes,version));
var current=WebZip(currentVersion);var future=WebZip(futureVersion);
Assert(WebLoad(current,currentVersion).Parts[3].Data.Length==1000000,"complete RC10 package accepted");Assert(WebLoad(future,futureVersion).Web,"future version accepted");
Reject(()=>FirmwarePackage.Load(current),"web package still requires independent release proof");
Reject(()=>WebLoad(current,currentVersion,Proof(current,currentVersion) with { EvidenceHash=new string('0',64)}),"diagnostic evidence mismatch");
Reject(()=>WebLoad(current,futureVersion),"manifest and release version mismatch");
Reject(()=>WebLoad(WebZip(currentVersion,m=>m["machine_firmware"]=true),currentVersion),"machine firmware rejected by isolated flasher");
Reject(()=>WebLoad(WebZip(currentVersion,editEvidence:e=>e["physical_authority"]=true),currentVersion),"physical authority rejected");
Reject(()=>WebLoad(WebZip(currentVersion,edit:m=>m["parts"]![3]!["offset"]=0),currentVersion),"wrong application offset");
Reject(()=>WebLoad(WebZip(currentVersion,appLength:0x1c0001),currentVersion),"application too large for actual partition");
Reject(()=>WebLoad(WebZip(currentVersion,editTable:(t,a)=>{a[4]!["offset"]=0x380000;System.Buffers.Binary.BinaryPrimitives.WriteInt32LittleEndian(t.AsSpan(132,4),0x380000);}),currentVersion),"overlapping partitions even with valid MD5 and manifest");
Reject(()=>WebLoad(WebZip(currentVersion,editTable:(t,a)=>{a[5]!["size"]=0x20000;System.Buffers.Binary.BinaryPrimitives.WriteInt32LittleEndian(t.AsSpan(168,4),0x20000);}),currentVersion),"partition exceeds physical flash");
// Production verification archives are visible but cannot enter the flash path.
byte[] InspectionZip(params (string Name,byte[] Data)[] entries)
{
    using var output=new MemoryStream();
    using(var archive=new ZipArchive(output,ZipArchiveMode.Create,true))
        foreach(var entry in entries){using var stream=archive.CreateEntry(entry.Name).Open();stream.Write(entry.Data);}
    return output.ToArray();
}
LocalArchive Inspect(byte[] data)=>FirmwarePackage.InspectLocal(new MemoryStream(data,false));
byte[] Msg(string s)=>Encoding.UTF8.GetBytes(s);
var reportZip=InspectionZip(("SUMMARY.md",Msg("Overall: PASS")),("context.json",Msg("{}")),("results.json",Msg("{}")));
var report=Inspect(reportZip);
Assert(report.FirmwareBytes==null&&report.Summary=="Overall: PASS","production report is read-only even when it claims PASS");
Reject(()=>FirmwarePackage.Identify(reportZip),"production report cannot identify as firmware");
Reject(()=>FirmwarePackage.Load(reportZip),"production report cannot load as firmware");
var fastZip=InspectionZip(("SUMMARY.md",Msg("Compile-only")),("fast-results.json",Msg("{}")));
Assert(Inspect(fastZip).FirmwareBytes==null&&Inspect(fastZip).Summary=="Compile-only","fast report read-only");
var sourceZip=InspectionZip((".github/workflows/gaggia-passive-bench-firmware.yml",Msg("workflow")),("esp32-dev/tools/esp32_port/diagnostics/run_diagnostics.py",Msg("source")));
Assert(Inspect(sourceZip).FirmwareBytes==null,"source archive is not firmware");
var previewZip=InspectionZip(("Gaggia-Web-Interface-Preview.html",Msg("<html></html>")));
Assert(Inspect(previewZip).FirmwareBytes==null,"standalone preview is not firmware");
var dupReport=InspectionZip(("SUMMARY.md",Msg("A")),("SUMMARY.md",Msg("B")),("fast-results.json",Msg("{}")));
Reject(()=>Inspect(dupReport),"duplicate summary rejected");
var bigReport=InspectionZip(("SUMMARY.md",new byte[FirmwarePackage.MaxSummary+1]),("fast-results.json",Msg("{}")));
Reject(()=>Inspect(bigReport),"oversized summary rejected");
var mixedReport=InspectionZip(("SUMMARY.md",Msg("PASS")),("fast-results.json",Msg("{}")),("firmware.bin",new byte[24]));
Assert(Inspect(mixedReport).FirmwareBytes==null,"report with binary still read-only");
Assert(Inspect(zip).FirmwareBytes!.SequenceEqual(zip),"historical package passed unchanged to existing validator");
Reject(()=>Inspect(new byte[FirmwarePackage.MaxInspectionZip+1]),"inspection archive limit");


// Local operational packages use different partition geometry than historical
// bench packages. The bytes below are test-only, not executable firmware.
byte[] OperationalZip(Action<JsonObject>? edit=null,bool corrupt=false,string? extra=null){
    using var src=new ZipArchive(new MemoryStream(zip),ZipArchiveMode.Read);
    var bins=new Dictionary<string,byte[]>();
    foreach(string name in new[]{"bootloader.bin","boot_app0.bin","firmware.bin"}){using var stream=src.GetEntry(name)!.Open();bins[name]=FirmwarePackage.BoundedRead(stream,4*1024*1024);}
    bins["firmware.bin"]=runtimeApp.ToArray();
    var table=Enumerable.Repeat((byte)0xff,3072).ToArray();int at=0;
    foreach(var r in new (string Name,byte Type,byte Sub,uint Offset,uint Size)[]{("nvs",1,2,0x9000,0x5000),("otadata",1,0,0xe000,0x2000),("app0",0,0x10,0x10000,0x1c0000),("app1",0,0x11,0x1d0000,0x1c0000),("spiffs",1,0x82,0x390000,0x60000),("coredump",1,3,0x3f0000,0x10000)}){
        var row=table.AsSpan(at,32);row.Clear();row[0]=0xaa;row[1]=0x50;row[2]=r.Type;row[3]=r.Sub;System.Buffers.Binary.BinaryPrimitives.WriteUInt32LittleEndian(row[4..],r.Offset);System.Buffers.Binary.BinaryPrimitives.WriteUInt32LittleEndian(row[8..],r.Size);Encoding.ASCII.GetBytes(r.Name).AsSpan().CopyTo(row[12..]);at+=32;
    }
    table[at]=table[at+1]=0xeb;System.Security.Cryptography.MD5.HashData(table.AsSpan(0,at)).CopyTo(table,at+16);bins["partitions.bin"]=table;
    var files=new JsonObject();foreach(var b in bins)files[b.Key]=new JsonObject{["bytes"]=b.Value.Length,["sha256"]=FirmwarePackage.Sha(b.Value)};
    var m=new JsonObject{["schema"]="gaggia-local-operational-build-v1",["target"]="esp32-wroom-local-commissioned",["hardware_qualified"]=false,["automatic_flash_authorized"]=false,["commit"]=null,["reviewed_header_sha256"]=null,["flash_bytes"]=4194304,["application_slot_bytes"]=1835008,["files"]=files};edit?.Invoke(m);
    if(corrupt)bins["firmware.bin"][25]^=1;
    using var ms=new MemoryStream();using(var dst=new ZipArchive(ms,ZipArchiveMode.Create,true)){foreach(var b in bins){using var o=dst.CreateEntry(b.Key).Open();o.Write(b.Value);}using(var o=dst.CreateEntry("operational-build.json").Open()){o.Write(Encoding.UTF8.GetBytes(m.ToJsonString()));}if(extra!=null){using var o=dst.CreateEntry(extra).Open();o.WriteByte(0);}}
    return ms.ToArray();
}
var operational=OperationalZip();Assert(FirmwarePackage.IsOperationalArchive(operational)&&FirmwarePackage.LoadOperational(operational).Operational,"local operational package format");
Reject(()=>FirmwarePackage.LoadOperational(OperationalZip(m=>m["hardware_qualified"]=true)),"reject unsupported qualification claim");
Reject(()=>FirmwarePackage.LoadOperational(OperationalZip(m=>m["application_slot_bytes"]=0)),"reject wrong slot size");
Reject(()=>FirmwarePackage.LoadOperational(OperationalZip(corrupt:true)),"reject altered operational image");
Reject(()=>FirmwarePackage.LoadOperational(OperationalZip(extra:"firmware.bin")),"reject duplicate operational entry");

// Anonymous public operational releases and local Actions wrapper compatibility.
string publicCommit=new string('a',40);
byte[] publicInner=OperationalZip(j=>j["commit"]=publicCommit);
var publicMeta=new JsonObject{["tag_name"]="gaggia-operational-51211073390-2",["name"]="RC10 R3 operational | "+publicCommit,["draft"]=false,["prerelease"]=true,["published_at"]="2026-12-23T10:00:00Z",["assets"]=new JsonArray(new JsonObject{["name"]=ActionsClient.InnerName,["state"]="uploaded",["size"]=publicInner.Length,["digest"]="sha256:"+FirmwarePackage.Sha(publicInner)})};
OperationalRelease? PublicFixture(Action<JsonObject>? edit=null){var j=publicMeta.DeepClone().AsObject();edit?.Invoke(j);using var d=System.Text.Json.JsonDocument.Parse(j.ToJsonString());return ReleaseClient.ParseOperationalRelease(d.RootElement);}
var publicRelease=PublicFixture()!;Assert(publicRelease!=null,"recognize public operational release");
var v1Release=PublicFixture(j=>{j["tag_name"]="gaggia-operational-v1-51211073390-2";j["name"]="Gaggia Operational Firmware v1 | "+publicCommit;})!;
Assert(v1Release!=null&&ReleaseClient.ValidateOperationalDownload(v1Release,publicInner).Run=="51211073390/2","v1 release discovered and validated");
var futureRelease=PublicFixture(j=>{j["tag_name"]="gaggia-operational-v2.3.4-51211073390-2";j["name"]="Gaggia Operational Firmware v2.3.4 | "+publicCommit;})!;
Assert(futureRelease!=null&&ReleaseClient.ValidateOperationalDownload(futureRelease,publicInner).Run=="51211073390/2","future version release discovered without revision allowlist");
Assert(PublicFixture(j=>{j["tag_name"]="gaggia-operational-v2.3-51211073390-2";j["name"]="Gaggia Operational Firmware v1 | "+publicCommit;})==null,"version/title mismatch rejected");
Assert(Inspect(InspectionZip((".github/workflows/gaggia-operational-firmware.yml",Msg("workflow")),(".github/scripts/build_operational_firmware.py",Msg("source")))).FirmwareBytes==null,"current lean source archive is read-only");
Assert(Inspect(InspectionZip(("gaggia-build-logs/compile.txt",Msg("log")))).FirmwareBytes==null,"current build diagnostics are read-only");

Assert(FlashTool.EraseArgs("COM4").Last()=="erase_flash"&&!FlashTool.EraseArgs("COM4").Contains("write_flash"),"explicit full flash erase only");
Assert(PublicFixture(j=>j["draft"]=true)==null,"draft release excluded");
Assert(PublicFixture(j=>j["tag_name"]="gaggia-wp54-validated-51211073390-2")==null,"historical release excluded");
Assert(PublicFixture(j=>j["assets"]![0]!["name"]="Gaggia-diagnostics.zip")==null,"diagnostic asset excluded");
Assert(PublicFixture(j=>j["assets"]![0]!["state"]="new")==null,"unfinished asset excluded");
Assert(PublicFixture(j=>j["assets"]![0]!.AsObject().Remove("digest"))!=null,"optional GitHub digest does not block download");
var publicPackage=ReleaseClient.ValidateOperationalDownload(publicRelease,publicInner);Assert(publicPackage.Operational&&publicPackage.Run=="51211073390/2"&&publicPackage.Commit==publicCommit,"public download loads operational images");
Assert(ReleaseClient.ValidateOperationalDownload(publicRelease with {Digest=null},publicInner).Operational,"inner validation works without outer digest");
Reject(()=>ReleaseClient.ValidateOperationalDownload(publicRelease with {Digest=new string('0',64)},publicInner),"reject corrupt public download");
Reject(()=>ReleaseClient.ValidateOperationalDownload(publicRelease with {Bytes=publicInner.Length+1},publicInner),"reject truncated public download");
Reject(()=>ReleaseClient.ValidateOperationalDownload(publicRelease with {Commit=new string('b',40)},publicInner),"reject mismatched source commit");
byte[] publicOuter=InspectionZip((ActionsClient.InnerName,publicInner),("compile.txt",Msg("test-only")),("firmware.bin",new byte[24]));
Assert(Inspect(publicOuter).FirmwareBytes!.SequenceEqual(publicInner),"local Actions wrapper accepted");
Reject(()=>ActionsClient.ExtractInner(InspectionZip(("firmware.bin",new byte[24]))),"reject missing inner archive");
Reject(()=>ActionsClient.ExtractInner(InspectionZip((ActionsClient.InnerName,publicInner),(ActionsClient.InnerName,publicInner))),"reject duplicate inner archive");
Reject(()=>Inspect(InspectionZip((ActionsClient.InnerName,zip))),"reject historical ZIP disguised as operational wrapper");
Reject(()=>ActionsClient.ExtractInner(InspectionZip((ActionsClient.InnerName,new byte[FirmwarePackage.MaxZip+1]))),"reject oversized inner archive");

// Optional exact real firmware package regression, never invokes the flash tool.
if(args.Length>1){
    var actual=FirmwarePackage.LoadOperational(File.ReadAllBytes(args[1]));
    Assert(actual.Operational&&actual.Parts.Length==4,"actual operational release package validated");
}

Console.WriteLine($"{checks} checks passed. No device access.");
