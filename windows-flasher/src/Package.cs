using System.IO.Compression;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.RegularExpressions;
using System.Text;
using System.Buffers.Binary;

namespace Gaggia.Flasher;

internal sealed record FlashPart(string Name, int Offset, byte[] Data, string Hash);
// Only ReleaseClient constructs a proof from GitHub HTTPS release metadata and
// the separate full diagnostic gate record. A ZIP cannot authorize itself.
internal sealed record RuntimeProof(string Tag, string Commit, string RunId, string Attempt, string ZipHash, int ZipBytes, int Revision=54, string? Version=null, DateTimeOffset? BuildTime=null);
internal sealed record WebProof(string Tag,string Commit,string ZipHash,int ZipBytes,string DiagnosticsHash,string EvidenceHash,string? Version=null);
internal sealed record PackageIdentity(string Kind,string Commit,string RunId,string Attempt,string? Version=null)
{
    internal bool Runtime => Kind=="runtime-usb-bench";
    internal bool Web => Kind=="isolated-web-usb-candidate";
    internal string Tag => Runtime||Web?$"gaggia-wp54-validated-{RunId}-{Attempt}":$"gaggia-wp53-passive-{RunId}-{Attempt}";
    internal string Asset => Web?FirmwarePackage.WebAssetForTag(Tag,Version):Runtime?FirmwarePackage.RuntimeAssetName:FirmwarePackage.AssetName;
}
internal sealed record FirmwarePackage(string Commit, string Run, FlashPart[] Parts, string Label, bool Web=false)
{
    internal const string AssetName = "Gaggia-WP53-Passive-USB-Bench.zip";
    internal const string RuntimeAssetName = "Gaggia-WP54-Runtime-USB-Bench.zip";
    // Explicit reviewed RC8.4.2 run only; never extend this from a ZIP's claims.
    internal const string WebAssetName = "Gaggia-WP60-RC8.4.2-Web-USB-Candidate.zip";
    internal const string WebNextAssetName = "Gaggia-WP60-RC8.4.3-Web-USB-Candidate.zip";
    internal const string WebNextSourcePin = "193c082f207fe518bd09349cfcc61c5709093a697068bf78e9c7533dd4f45b79";
    internal const string WebDualAssetName = "Gaggia-WP60-RC8.4.4-Web-USB-Candidate.zip";
    internal const string WebDualSourcePin = "a97048fe39d552669bf0fa40ae7f49849e243a2f6844c091bc42c8290b979995";
    internal const string WebRc9AssetName = "Gaggia-WP60-RC9.0-Web-USB-Candidate.zip";
    internal const string WebRc9SourcePin = "b385c3cf9397278c68df0d5b14defed9aacb096d8727ee44960d7e17610a2288";
    internal const string WebRc10AssetName = "Gaggia-WP60-RC10-integrated-Web-USB-Candidate.zip";
    internal const string WebRc10Version = "WP60 RC10-integrated";
    internal const string WebRc10SourcePin = "cd8aeddb1a03196d8b02a9182a001749820fe475ffd02a241ff7f32e4166d0df";
    internal static bool IsNextWebVersion(string? version) => version is "WP60 RC8.4.3" or "WP60 RC8.4.4" or "WP60 RC9.0" or WebRc10Version;
    internal static string WebAssetForTag(string tag,string? version=null)
    {
        if(tag==WebTag)return WebAssetName;
        Require(IsNextWebVersion(version),"Unreviewed web release version.");
        return version==WebRc10Version?WebRc10AssetName:version=="WP60 RC9.0"?WebRc9AssetName:version=="WP60 RC8.4.4"?WebDualAssetName:WebNextAssetName;
    }
    internal const string WebTag = "gaggia-wp54-validated-50440995107-1";
    internal const string WebCommit = "298eedc7768c35ab040c9426f53a712a0bc2944a";
    internal const string WebEvidenceHash = "3c7d2512caa2b09b941073570389787e69e8355ee8b2868a2566ee15bd295aca";
    internal const string WebFirmwareHash = "eb2b109f64b72f867c2ed7d31b1baac37e8cc1da01d9a79c130fcb10f785ba57";
    internal const string WebPartitionHash = "b8a579361a5c2bf99e12fb82332892b2cc6c1c2aba69aa043ed733af2b3b02b3";
    internal const int WebFirmwareBytes = 1053344;
    internal const string GateAssetName = "Gaggia-WP54-release-gate.json";
    internal const int MaxZip = 4 * 1024 * 1024;
    private static readonly (string Name, int Offset, int Size, string Hash)[] Approved =
    [
        ("bootloader.bin", 0x1000, 17536, "3d234a7471f67b013686dabd4dee7c1fa915c9928463616a94bc9297acf1abf8"),
        ("partitions.bin", 0x8000, 3072, "148b959cbff1c38aa8e1d5c0ba9d612c54997b945e56a63f41223eef650653a1"),
        ("boot_app0.bin", 0xe000, 8192, "f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0"),
        ("firmware.bin", 0x10000, 269232, "f00cef0f7ec1c886fba5ece2e66d3f8374a1562a5d1c60d48b670f50b4f4672e")
    ];
    internal static string Sha(byte[] bytes) => Convert.ToHexString(SHA256.HashData(bytes)).ToLowerInvariant();
    internal static void Require(bool condition, string message) { if (!condition) throw new InvalidDataException(message); }
    internal static bool IsHash(string? h) => h!=null && Regex.IsMatch(h,@"\A[0-9a-f]{64}\z");
    internal static byte[] BoundedRead(Stream stream, int max)
    {
        using var ms=new MemoryStream();var buf=new byte[8192];int n;
        while((n=stream.Read(buf,0,buf.Length))!=0){Require(ms.Length+n<=max,"Input exceeds size limit.");ms.Write(buf,0,n);}return ms.ToArray();
    }
    private static byte[] ReadEntry(ZipArchiveEntry e,int max)
    {
        Require(e.Length<=max&&e.Length>0,"Invalid entry size: "+e.FullName);using var s=e.Open();var b=BoundedRead(s,max);Require(b.LongLength==e.Length,"ZIP length mismatch.");return b;
    }
    internal static void UniqueJson(JsonElement e)
    {
        if(e.ValueKind==JsonValueKind.Object){var names=new HashSet<string>(StringComparer.Ordinal);foreach(var p in e.EnumerateObject()){Require(names.Add(p.Name),"Duplicate JSON member: "+p.Name);UniqueJson(p.Value);}}
        else if(e.ValueKind==JsonValueKind.Array)foreach(var item in e.EnumerateArray())UniqueJson(item);
    }
    private static Dictionary<string,ZipArchiveEntry> Entries(ZipArchive z)
    {
        var allowed=Approved.Select(x=>x.Name).Concat(["manifest.json","composition-evidence.json","README.txt"]).ToHashSet(StringComparer.Ordinal);
        Require(z.Entries.Count==allowed.Count,"Wrong ZIP layout. Select the flat firmware ZIP from GitHub Releases (Assets), not the outer Actions ZIP, source ZIP or diagnostics ZIP.");
        var entries=new Dictionary<string,ZipArchiveEntry>(StringComparer.Ordinal);
        foreach(var e in z.Entries)Require(allowed.Contains(e.FullName)&&entries.TryAdd(e.FullName,e),"Unexpected or duplicate ZIP path: "+e.FullName+". Firmware files must be at the archive root.");return entries;
    }
    private static PackageIdentity ParseIdentity(JsonElement r)
    {
        UniqueJson(r);string S(string k)=>r.GetProperty(k).GetString()??"";
        Require(r.GetProperty("schema_version").GetInt32()==1,"Unsupported manifest schema.");
        string kind=S("kind"),commit=S("source_commit"),run=S("github_run_id"),attempt=S("github_run_attempt");
        Require(kind is "passive-usb-bench" or "runtime-usb-bench" or "isolated-web-usb-candidate","Unsupported firmware type. Only approved isolated USB benches and reviewed web candidates are supported.");
        Require(Regex.IsMatch(commit,@"\A[0-9a-f]{40}\z")&&Regex.IsMatch(run,@"\A[0-9]{1,20}\z")&&Regex.IsMatch(attempt,@"\A[0-9]{1,10}\z"),"Invalid build provenance.");
        return new(kind,commit,run,attempt,r.TryGetProperty("firmware_version",out var version)?version.GetString():null);
    }
    internal static PackageIdentity Identify(byte[] zip)
    {
        Require(zip.Length is >0 and <=MaxZip,"ZIP exceeds limit or is empty.");using var z=new ZipArchive(new MemoryStream(zip,false),ZipArchiveMode.Read);var entries=Entries(z);using var doc=JsonDocument.Parse(ReadEntry(entries["manifest.json"],32768));return ParseIdentity(doc.RootElement);
    }
    private static void Image(byte[] b,string label)
    {
        Require(b.Length>=24&&b[0]==0xe9&&b[1]>0&&b[2]==2&&b[3]==0x20&&b[12]==0&&b[13]==0,label+": expected original ESP32 / DIO / 40 MHz / 4 MB image header.");
    }
    internal static FirmwarePackage Load(byte[] zip,string? sidecar=null,string? expectedTag=null,RuntimeProof? proof=null,WebProof? webProof=null)
    {
        Require(zip.Length is >0 and <=MaxZip,"ZIP exceeds limit or is empty.");
        using var z=new ZipArchive(new MemoryStream(zip,false),ZipArchiveMode.Read);var entries=Entries(z);
        using var doc=JsonDocument.Parse(ReadEntry(entries["manifest.json"],32768));var r=doc.RootElement;var id=ParseIdentity(r);
        string S(string k)=>r.GetProperty(k).GetString()??"";int N(string k)=>r.GetProperty(k).GetInt32();bool B(string k)=>r.GetProperty(k).GetBoolean();
        string zipHash=Sha(zip);
        if(id.Web)return LoadWeb(zip,entries,r,id,sidecar,expectedTag,webProof);
        if(sidecar!=null){var m=Regex.Match(sidecar,@"\A([0-9a-fA-F]{64})[ \t]+\*?"+Regex.Escape(id.Asset)+@"\r?\n?\z");Require(m.Success&&m.Groups[1].Value.Equals(zipHash,StringComparison.OrdinalIgnoreCase),"Release ZIP checksum mismatch.");}
        Require(expectedTag==null||expectedTag==id.Tag,"Release tag does not match manifest. WP54 requires the new consolidated verified release, not the earlier standalone build.");
        Require(S("chip")=="esp32"&&N("flash_size_bytes")==4194304&&S("flash_mode")=="dio"&&N("flash_frequency_hz")==40000000&&N("monitor_baud")==115200,"Unsupported target. Original ESP32 / 4 MB / DIO / 40 MHz / 115200 only.");
        Require(!B("machine_firmware")&&!B("hardware_qualified")&&B("requires_isolated_usb_module")&&!B("automatic_erase"),"Unsupported safety classification.");
        Require(S("verified_source_checkpoint")=="50238071348-1"&&S("platformio")=="6.1.18"&&S("platform")=="espressif32@6.12.0","Unknown verified source checkpoint or toolchain.");
        if(id.Runtime)
        {
            Require(B("synthetic_only"),"WP54 must be synthetic-only.");
            Require(proof!=null,"WP54 requires online verification against the official consolidated GitHub release. Download & validate from Releases or open its exact local ZIP while online.");
            Require(proof!.Tag==id.Tag&&proof.Commit==id.Commit&&proof.RunId==id.RunId&&proof.Attempt==id.Attempt&&proof.ZipBytes==zip.Length&&proof.ZipHash==zipHash,"WP54 ZIP does not match the official validated release digest and run.");
        }
        var parts=r.GetProperty("parts");Require(parts.GetArrayLength()==4,"Wrong image count.");var result=new List<FlashPart>();
        foreach(var a in Approved)
        {
            var matches=parts.EnumerateArray().Where(p=>p.GetProperty("path").GetString()==a.Name).ToArray();Require(matches.Length==1,"Missing or duplicate image: "+a.Name);var p=matches[0];int size=p.GetProperty("bytes").GetInt32();string hash=p.GetProperty("sha256").GetString()??"";
            int max=a.Name switch{"bootloader.bin"=>0x7000,"partitions.bin"=>0x1000,"boot_app0.bin"=>0x2000,_=>0x140000};
            Require(p.GetProperty("offset").GetInt32()==a.Offset&&size>0&&size<=max&&IsHash(hash),"Invalid image metadata: "+a.Name);
            if(!id.Runtime||a.Name is "partitions.bin" or "boot_app0.bin")Require(size==a.Size&&hash==a.Hash,"Unapproved fixed image metadata: "+a.Name);
            var bytes=ReadEntry(entries[a.Name],max);Require(bytes.Length==size&&Sha(bytes)==hash,"Image checksum mismatch: "+a.Name);result.Add(new(a.Name,a.Offset,bytes,hash));
        }
        Image(result[0].Data,"Bootloader");Image(result[3].Data,"Application");
        var table=result[1].Data;var partitions=r.GetProperty("partitions");int index=0;uint appCapacity=0;
        foreach(var p in partitions.EnumerateArray())
        {
            Require(index<table.Length-32,"Partition table too long.");var row=table.AsSpan(index,32);Require(row[0]==0xaa&&row[1]==0x50,"Invalid partition entry.");string name=Encoding.ASCII.GetString(row.Slice(12,16)).TrimEnd('\0');
            uint U(int i)=>BinaryPrimitives.ReadUInt32LittleEndian(table.AsSpan(index+i,4));
            Require(p.GetProperty("name").GetString()==name&&p.GetProperty("type").GetInt32()==row[2]&&p.GetProperty("subtype").GetInt32()==row[3]&&p.GetProperty("offset").GetUInt32()==U(4)&&p.GetProperty("size").GetUInt32()==U(8)&&p.GetProperty("flags").GetUInt32()==U(28),"Partition manifest mismatch.");
            if(row[2]==0&&row[3]==0x10&&U(4)==0x10000)appCapacity=U(8);index+=32;
        }
        Require(index==6*32&&table[index]==0xeb&&table[index+1]==0xeb&&appCapacity>0&&result[3].Data.Length<=appCapacity,"Unexpected partition count or capacity.");
        Require(MD5.HashData(table.AsSpan(0,index)).AsSpan().SequenceEqual(table.AsSpan(index+16,16)),"Partition MD5 mismatch.");
        using var evidence=JsonDocument.Parse(ReadEntry(entries["composition-evidence.json"],32768));var e=evidence.RootElement;UniqueJson(e);
        int E(string k)=>e.GetProperty(k).GetInt32();bool EB(string k)=>e.GetProperty(k).GetBoolean();
        Require(E("forced_anchors")==0&&!EB("hardware_qualification")&&E("binary_bytes")==result[3].Data.Length&&e.GetProperty("binary_sha256").GetString()==result[3].Hash,"Composition mismatch.");
        string version=id.Runtime?"WP54":"WP53";
        if(id.Runtime)
        {
            int rev=r.TryGetProperty("development_revision",out var rv)?rv.GetInt32():54;
            int evidenceRev=e.TryGetProperty("development_revision",out var er)?er.GetInt32():54;
            Require(rev==evidenceRev&&rev==proof!.Revision,"Runtime revision mismatch between gate, manifest and composition.");
            int expectedTasks=rev>=60?3:2;
            version=ReleaseClient.VersionFromName(r.TryGetProperty("name",out var nm)?nm.GetString():null)??$"WP{rev}";
            if(proof!.Version!=null){
                Require(S("release_protocol")=="wp54-runtime-v1"&&S("firmware_version")==proof.Version&&ReleaseClient.ParseTimestamp(S("build_completed_utc"))==proof.BuildTime&&ReleaseClient.ParseTimestamp(e.GetProperty("build_completed_utc").GetString())==proof.BuildTime,"Verified firmware identity mismatch.");
                version=proof.Version;
                Require(Encoding.ASCII.GetString(result[3].Data).Contains(version+" DEVICE REGRESSION SUMMARY",StringComparison.Ordinal),"Version-specific binary identity missing.");
            }
            Require(E("machine_driver_symbols")==0&&E("project_machine_driver_sources")==0&&E("runtime_tasks")==expectedTasks&&E("synthetic_controller_headers")==25&&EB("synthetic_only"),"WP54 runtime composition mismatch.");
            Require(result[3].Data.AsSpan().IndexOf("GAGGIA WP54 RUNTIME USB BENCH - MACHINE DISCONNECTED"u8)>=0,"WP54 bench identity missing.");
        }
        else Require(E("project_machine_sources")==0&&E("machine_symbols")==0,"WP53 composition mismatch.");
        var units=e.GetProperty("translation_units");Require(units.GetArrayLength()==1&&units[0].GetString()=="src/main.cpp","Unexpected source composition.");
        _=ReadEntry(entries["README.txt"],8192);
        return new(id.Commit,id.RunId+"-"+id.Attempt,result.ToArray(),id.Runtime?version+" verified synthetic runtime USB bench"+(proof!.BuildTime is DateTimeOffset t?" | Built "+ReleaseClient.LocalTimestamp(t,TimeZoneInfo.Local):""):"WP53 pinned passive USB bench");
    }
    internal static void ValidateWebEvidence(byte[] bytes)
    {
        Require(Sha(bytes)==WebEvidenceHash,"Web composition evidence differs from reviewed diagnostics.");
        using var doc=JsonDocument.Parse(bytes);var e=doc.RootElement;UniqueJson(e);
        Require(e.GetProperty("schema_version").GetInt32()==1&&e.GetProperty("source_commit").GetString()==WebCommit&&e.GetProperty("run_id").GetString()=="50440995107"&&e.GetProperty("run_attempt").GetString()=="1","Web evidence provenance mismatch.");
        Require(!e.GetProperty("physical_authority").GetBoolean()&&!e.GetProperty("hardware_qualified").GetBoolean()&&e.GetProperty("firmware_sha256").GetString()==WebFirmwareHash,"Web composition authority or binary mismatch.");
        var units=e.GetProperty("project_translation_units");Require(units.GetArrayLength()==1&&units[0].GetString()=="isolated_web/src/main.cpp","Unexpected web translation units.");
        Require(e.GetProperty("partition_budget").GetProperty("binary_bytes").GetInt32()==WebFirmwareBytes,"Web memory evidence mismatch.");
    }
    // RC8.4.3 is pinned to its reviewed complete build dependency closure,
    // not to an as-yet unknown future run ID. Official GitHub release gate,
    // archive digest and inspected binary evidence are additionally mandatory.
    internal static (string Hash,int Bytes) ValidateNextWebEvidence(byte[] bytes,string tag,string commit,string version="WP60 RC8.4.3")
    {
        Require(ReleaseClient.IsRuntimeTag(tag),"Invalid web release tag.");
        using var doc=JsonDocument.Parse(bytes);var e=doc.RootElement;UniqueJson(e);
        var suffix=tag["gaggia-wp54-validated-".Length..].Split('-');
        Require(e.GetProperty("schema_version").GetInt32()==1&&e.GetProperty("source_commit").GetString()==commit&&e.GetProperty("run_id").GetString()==suffix[0]&&e.GetProperty("run_attempt").GetString()==suffix[1],"Web inspection provenance mismatch.");
        Require(!e.GetProperty("physical_authority").GetBoolean()&&!e.GetProperty("hardware_qualified").GetBoolean(),"Not an isolated web candidate.");
        var units=e.GetProperty("project_translation_units");Require(units.GetArrayLength()==1&&units[0].GetString()=="isolated_web/src/main.cpp","Unexpected web source composition.");
        var source=e.GetProperty("source_sha256").EnumerateObject().OrderBy(x=>x.Name,StringComparer.Ordinal).ToArray();
        Require(source.Length==(version==WebRc10Version?91:64)&&source.All(x=>IsHash(x.Value.GetString())),"Invalid reviewed source manifest.");
        string canonical=string.Concat(source.Select(x=>x.Value.GetString()+"  "+x.Name+"\n"));Require(IsNextWebVersion(version),"Unreviewed web version.");Require(Sha(Encoding.UTF8.GetBytes(canonical))==(version==WebRc10Version?WebRc10SourcePin:version=="WP60 RC9.0"?WebRc9SourcePin:version=="WP60 RC8.4.4"?WebDualSourcePin:WebNextSourcePin),"Web source dependency closure differs from reviewed source.");
        string hash=e.GetProperty("firmware_sha256").GetString()??"";var budget=e.GetProperty("partition_budget");int size=budget.GetProperty("binary_bytes").GetInt32();
        Require(IsHash(hash)&&size>24&&size<=0x1c0000&&budget.GetProperty("static_ram").GetProperty("remaining_bytes").GetInt32()>=32768&&IsHash(e.GetProperty("elf_sha256").GetString()),"Invalid inspected application or memory evidence.");return (hash,size);
    }
    internal static void ValidateWebProof(WebProof? proof,string tag,string commit,int zipBytes,string zipHash)
    {
        Require(proof!=null,"Web candidate requires online validation against its reviewed GitHub release.");
        Require(proof!.Tag==tag&&proof.Commit==commit&&proof.ZipBytes==zipBytes&&proof.ZipHash==zipHash&&IsHash(proof.DiagnosticsHash)&&IsHash(proof.EvidenceHash),"Web release proof mismatch.");
        if(IsNextWebVersion(proof.Version))Require(tag!=WebTag&&ReleaseClient.IsRuntimeTag(tag),"Invalid next candidate provenance.");
        else Require(proof.Version==null&&tag==WebTag&&commit==WebCommit&&proof.EvidenceHash==WebEvidenceHash,"Unreviewed legacy web run.");
    }
    private static FirmwarePackage LoadWeb(byte[] zip,Dictionary<string,ZipArchiveEntry> entries,JsonElement r,PackageIdentity id,string? sidecar,string? expectedTag,WebProof? proof)
    {
        string S(string k)=>r.GetProperty(k).GetString()??"";int N(string k)=>r.GetProperty(k).GetInt32();bool B(string k)=>r.GetProperty(k).GetBoolean();
        string hash=Sha(zip);ValidateWebProof(proof,id.Tag,id.Commit,zip.Length,hash);
        bool next=IsNextWebVersion(proof!.Version);string version=proof.Version??"WP60 RC8.4.2";
        Require(expectedTag==id.Tag&&sidecar!=null&&Regex.IsMatch(sidecar,@"\A"+hash+@"[ \t]+\*?"+Regex.Escape(WebAssetForTag(id.Tag,version))+@"\r?\n?\z"),"Web release tag or ZIP checksum mismatch.");
        Require(S("firmware_version")==version&&S("release_protocol")=="wp60-web-usb-candidate-v1","Unsupported web version or protocol.");
        Require(S("chip")=="esp32"&&N("flash_size_bytes")==4194304&&S("flash_mode")=="dio"&&N("flash_frequency_hz")==40000000&&N("monitor_baud")==115200,"Unsupported web target.");
        Require(!B("machine_firmware")&&!B("hardware_qualified")&&B("requires_isolated_usb_module")&&!B("automatic_erase")&&B("synthetic_only"),"Unsupported web safety classification.");
        var evidence=ReadEntry(entries["composition-evidence.json"],32768);Require(Sha(evidence)==proof.EvidenceHash,"ZIP inspection differs from official diagnostics.");
        string approvedHash=WebFirmwareHash;int approvedBytes=WebFirmwareBytes;if(next)(approvedHash,approvedBytes)=ValidateNextWebEvidence(evidence,id.Tag,id.Commit,version);else ValidateWebEvidence(evidence);
        var parts=r.GetProperty("parts");Require(parts.GetArrayLength()==4,"Wrong web image count.");var result=new List<FlashPart>();
        foreach(var a in Approved)
        {
            var matches=parts.EnumerateArray().Where(p=>p.GetProperty("path").GetString()==a.Name).ToArray();Require(matches.Length==1,"Missing or duplicate web image: "+a.Name);var p=matches[0];
            int max=a.Name switch{"bootloader.bin"=>0x7000,"partitions.bin"=>3072,"boot_app0.bin"=>8192,_=>0x1c0000};
            int size=p.GetProperty("bytes").GetInt32();string h=p.GetProperty("sha256").GetString()??"";
            Require(p.GetProperty("offset").GetInt32()==a.Offset&&size>0&&size<=max&&IsHash(h),"Invalid web image metadata: "+a.Name);
            var bytes=ReadEntry(entries[a.Name],max);Require(bytes.Length==size&&Sha(bytes)==h,"Web image checksum mismatch: "+a.Name);
            if(a.Name=="partitions.bin")Require(size==3072&&h==WebPartitionHash,"Unapproved web partition table.");
            if(a.Name=="boot_app0.bin")Require(size==a.Size&&h==a.Hash,"Unapproved OTA selection image.");
            if(a.Name=="firmware.bin")Require(size==approvedBytes&&h==approvedHash,"Web application differs from reviewed diagnostics.");
            result.Add(new(a.Name,a.Offset,bytes,h));
        }
        Image(result[0].Data,"Web bootloader");Image(result[3].Data,"Web application");
        Require(result[3].Data.AsSpan().IndexOf(Encoding.ASCII.GetBytes("GAGGIA "+version+" WEB USB CANDIDATE - MACHINE DISCONNECTED"))>=0&&result[3].Data.AsSpan().IndexOf("USB-ONLY SYNTHETIC WEB TEST"u8)>=0,"Web identity markers missing.");
        var table=result[1].Data;var partitions=r.GetProperty("partitions");Require(partitions.GetArrayLength()==6,"Wrong web partition count.");int index=0;
        foreach(var p in partitions.EnumerateArray())
        {
            var row=table.AsSpan(index,32);string name=Encoding.ASCII.GetString(row.Slice(12,16)).TrimEnd('\0');
            uint U(int i)=>BinaryPrimitives.ReadUInt32LittleEndian(table.AsSpan(index+i,4));
            Require(p.GetProperty("name").GetString()==name&&p.GetProperty("type").GetInt32()==row[2]&&p.GetProperty("subtype").GetInt32()==row[3]&&p.GetProperty("offset").GetUInt32()==U(4)&&p.GetProperty("size").GetUInt32()==U(8)&&p.GetProperty("flags").GetUInt32()==U(28),"Web partition manifest mismatch.");index+=32;
        }
        _=ReadEntry(entries["README.txt"],8192);
        return new(id.Commit,id.RunId+"-"+id.Attempt,result.ToArray(),version+" verified synthetic web USB candidate "+(next?"(test storage)":"(RAM-only)"),true);
    }
    internal void Stage(string dir)
    {
        Directory.CreateDirectory(dir);foreach(var p in Parts){Require(Sha(p.Data)==p.Hash,"In-memory image changed.");using var f=new FileStream(Path.Combine(dir,p.Name),FileMode.CreateNew,FileAccess.Write,FileShare.None);f.Write(p.Data);}
    }
}
