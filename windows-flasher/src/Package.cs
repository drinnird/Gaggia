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
// A diagnostic/source archive is a read-only input, never a FirmwarePackage.
internal sealed record LocalArchive(byte[]? FirmwareBytes,string Message,string? Summary=null);
internal sealed record FirmwarePackage(string Commit, string Run, FlashPart[] Parts, string Label, bool Web=false, bool Operational=false)
{
    internal const string AssetName = "Gaggia-WP53-Passive-USB-Bench.zip";
    internal const string RuntimeAssetName = "Gaggia-WP54-Runtime-USB-Bench.zip";
    // The package protocol determines compatibility, not a source revision or a release allowlist.
    internal static bool ValidWebVersion(string? version) => version != null && Regex.IsMatch(version, @"\AWP[0-9]{1,4}(?:\.[0-9]{1,3})?(?: RC[0-9]{1,3}(?:\.[0-9]{1,3}){0,3}(?:-[A-Za-z0-9]+(?:[.-][A-Za-z0-9]+)*)?)?\z") && version.Length <= 80;
    internal static string WebAssetForTag(string tag,string? version=null)
    {
        Require(ReleaseClient.IsRuntimeTag(tag)&&ValidWebVersion(version),"Invalid web release metadata.");
        return "Gaggia-"+version!.Replace(' ','-')+"-Web-USB-Candidate.zip";
    }
    internal static string? WebVersionFromAsset(string? asset)
    {
        const string prefix="Gaggia-", suffix="-Web-USB-Candidate.zip";
        if(asset==null||asset.Length<=prefix.Length+suffix.Length||!asset.StartsWith(prefix,StringComparison.Ordinal)||!asset.EndsWith(suffix,StringComparison.Ordinal))return null;
        string version=asset[prefix.Length..^suffix.Length];
        int i=version.IndexOf("-RC",StringComparison.Ordinal);if(i>=0)version=version[..i]+" "+version[(i+1)..];
        return ValidWebVersion(version)?version:null;
    }
    internal const string GateAssetName = "Gaggia-WP54-release-gate.json";
    internal const int MaxZip = 4 * 1024 * 1024;
    internal const int MaxInspectionZip = 32 * 1024 * 1024;
    internal const int MaxSummary = 64 * 1024;
    internal const string VerificationNotice = "RC10 R3 Production Readiness publishes verification diagnostics only; no flashable firmware is published by that workflow. Older isolated USB packages remain supported.";
    // Inspect archive names only. Do not extract files or treat a report as release proof.
    internal static LocalArchive InspectLocal(Stream input)
    {
        byte[] bytes=BoundedRead(input,MaxInspectionZip);
        using var archive=new ZipArchive(new MemoryStream(bytes,false),ZipArchiveMode.Read);
        var names=archive.Entries.Select(e=>e.FullName).ToHashSet(StringComparer.Ordinal);
        bool diagnostic=names.Contains("SUMMARY.md")&&((names.Contains("context.json")&&names.Contains("results.json"))||names.Contains("fast-results.json"));
        if(diagnostic)
        {
            var summaries=archive.Entries.Where(e=>e.FullName=="SUMMARY.md").ToArray();
            Require(summaries.Length==1,"Duplicate diagnostic summary.");
            string summary=Encoding.UTF8.GetString(ReadEntry(summaries[0],MaxSummary));
            return new(null,"Verification report only (not firmware). "+VerificationNotice,summary);
        }
        if((names.Contains(".github/workflows/gaggia-passive-bench-firmware.yml")&&names.Contains("esp32-dev/tools/esp32_port/diagnostics/run_diagnostics.py"))||
            (names.Contains(".github/workflows/gaggia-operational-firmware.yml")&&names.Contains(".github/scripts/build_operational_firmware.py")))
            return new(null,"Firmware source archive, not a flashable package. "+VerificationNotice);
        if(!names.Contains(ActionsClient.InnerName)&&names.Any(n=>n.StartsWith("gaggia-build-logs/",StringComparison.Ordinal)||n.StartsWith("gaggia-ci-logs/",StringComparison.Ordinal)))
            return new(null,"Build diagnostics only. No firmware loaded.");
        if(names.Contains("Gaggia-Web-Interface-Preview.html"))
            return new(null,"Standalone browser preview, not firmware. Extract the HTML and open it in a browser; do not flash it.");
        if(names.Contains(ActionsClient.InnerName)){var inner=ActionsClient.ExtractInner(bytes);LoadOperational(inner);return new(inner,"Validate operational ZIP from local Actions wrapper (not independently authenticated).");}
        if(names.Contains("operational-build.json"))return new(bytes,"Validate local operational firmware build (not hardware qualification).");
        Require(bytes.Length is >0 and <=MaxZip,"Firmware ZIP exceeds the 4 MiB package limit. Select the inner validated isolated USB package, not source or Actions output.");
        return new(bytes,"Validate isolated USB firmware package.");
    }
    private static readonly (string Name, int Offset, int Max)[] Regions =
    [
        ("bootloader.bin", 0x1000, 0x7000),
        ("partitions.bin", 0x8000, 0xc00),
        ("boot_app0.bin", 0xe000, 0x2000),
        ("firmware.bin", 0x10000, 0x3f0000)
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
        var allowed=Regions.Select(x=>x.Name).Concat(["manifest.json","composition-evidence.json","README.txt"]).ToHashSet(StringComparer.Ordinal);
        Require(z.Entries.Count==allowed.Count,"Wrong ZIP layout. Select a flat isolated USB firmware ZIP from GitHub Releases (Assets), not an outer Actions ZIP, source ZIP or diagnostics ZIP. RC10 R3 production verification does not publish firmware.");
        var entries=new Dictionary<string,ZipArchiveEntry>(StringComparer.Ordinal);
        foreach(var e in z.Entries)Require(allowed.Contains(e.FullName)&&entries.TryAdd(e.FullName,e),"Unexpected or duplicate ZIP path: "+e.FullName+". Firmware files must be at the archive root.");return entries;
    }
    private static PackageIdentity ParseIdentity(JsonElement r)
    {
        UniqueJson(r);string S(string k)=>r.GetProperty(k).GetString()??"";
        Require(r.GetProperty("schema_version").GetInt32()==1,"Unsupported manifest schema.");
        string kind=S("kind"),commit=S("source_commit"),run=S("github_run_id"),attempt=S("github_run_attempt");
        Require(kind is "passive-usb-bench" or "runtime-usb-bench" or "isolated-web-usb-candidate","Unsupported firmware type. Only isolated USB benches and web candidates are supported.");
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
    internal static bool IsOperationalArchive(byte[] zip)
    {
        using var z=new ZipArchive(new MemoryStream(zip,false),ZipArchiveMode.Read);
        return z.Entries.Any(e=>e.FullName=="operational-build.json");
    }
    // Operational package validator, shared by public downloads and local ZIPs.
    // Structural/checksum validation is not physical qualification.
    internal static FirmwarePackage LoadOperational(byte[] zip)
    {
        Require(zip.Length is >0 and <=MaxZip,"Operational firmware ZIP exceeds 4 MiB.");
        using var z=new ZipArchive(new MemoryStream(zip,false),ZipArchiveMode.Read);
        var allowed=Regions.Select(x=>x.Name).Append("operational-build.json").ToHashSet(StringComparer.Ordinal);
        var entries=new Dictionary<string,ZipArchiveEntry>(StringComparer.Ordinal);
        foreach(var e in z.Entries)Require(allowed.Contains(e.FullName)&&entries.TryAdd(e.FullName,e),"Unexpected or duplicate operational archive path.");
        Require(entries.Count==allowed.Count,"Incomplete operational package; select inner Gaggia-operational-firmware.zip.");
        using var doc=JsonDocument.Parse(ReadEntry(entries["operational-build.json"],32768));var m=doc.RootElement;UniqueJson(m);
        Require(m.GetProperty("schema").GetString()=="gaggia-local-operational-build-v1"&&m.GetProperty("target").GetString()=="esp32-wroom-local-commissioned", "Wrong operational target or schema.");
        Require(!m.GetProperty("hardware_qualified").GetBoolean()&&!m.GetProperty("automatic_flash_authorized").GetBoolean(),"Invalid operational qualification claim.");
        Require(m.GetProperty("flash_bytes").GetInt32()==4194304&&m.GetProperty("application_slot_bytes").GetInt32()==1835008,"Wrong flash geometry.");
        var review=m.GetProperty("reviewed_header_sha256");Require(review.ValueKind==JsonValueKind.Null||(review.ValueKind==JsonValueKind.String&&IsHash(review.GetString())),"Invalid review hash.");
        var files=m.GetProperty("files");Require(files.ValueKind==JsonValueKind.Object&&files.EnumerateObject().Count()==4,"Wrong image manifest.");
        var parts=new List<FlashPart>();
        foreach(var region in Regions){var data=files.GetProperty(region.Name);int size=data.GetProperty("bytes").GetInt32();string hash=data.GetProperty("sha256").GetString()??"";
            int max=region.Name=="firmware.bin"?1835008:region.Max;
            Require(size>0&&size<=max&&IsHash(hash),"Invalid operational image metadata.");
            if(region.Name is "partitions.bin" or "boot_app0.bin")Require(size==max,"Invalid fixed image length.");
            var bytes=ReadEntry(entries[region.Name],max);Require(bytes.Length==size&&Sha(bytes)==hash,"Operational image checksum mismatch.");parts.Add(new(region.Name,region.Offset,bytes,hash));}
        Image(parts[0].Data,"Bootloader");Image(parts[3].Data,"Application");
        var table=parts[1].Data;var expected=new (string Name,byte Type,byte Sub,uint Offset,uint Size)[]{("nvs",1,2,0x9000,0x5000),("otadata",1,0,0xe000,0x2000),("app0",0,0x10,0x10000,0x1c0000),("app1",0,0x11,0x1d0000,0x1c0000),("spiffs",1,0x82,0x390000,0x60000),("coredump",1,3,0x3f0000,0x10000)};
        int at=0;foreach(var e in expected){var row=table.AsSpan(at,32);Require(row[0]==0xaa&&row[1]==0x50&&row[2]==e.Type&&row[3]==e.Sub&&BinaryPrimitives.ReadUInt32LittleEndian(row[4..])==e.Offset&&BinaryPrimitives.ReadUInt32LittleEndian(row[8..])==e.Size&&Encoding.ASCII.GetString(row.Slice(12,16)).TrimEnd('\0')==e.Name&&BinaryPrimitives.ReadUInt32LittleEndian(row[28..])==0,"Operational partition layout mismatch.");at+=32;}
        Require(table[at]==0xeb&&table[at+1]==0xeb&&table.AsSpan(at+2,14).ToArray().All(x=>x==0xff)&&MD5.HashData(table.AsSpan(0,at)).AsSpan().SequenceEqual(table.AsSpan(at+16,16))&&table.AsSpan(at+32).ToArray().All(x=>x==0xff),"Operational partition integrity mismatch.");
        var selector=parts[2].Data;Require(BinaryPrimitives.ReadUInt32LittleEndian(selector.AsSpan(0,4))==1&&BinaryPrimitives.ReadUInt32LittleEndian(selector.AsSpan(28,4))==0x4743989a&&(BinaryPrimitives.ReadUInt32LittleEndian(selector.AsSpan(4096,4)) is 0 or uint.MaxValue)&&selector.AsSpan(4100,28).ToArray().All(b=>b==0xff),"Invalid app0 selector.");
        var commit=m.GetProperty("commit");string id=commit.ValueKind==JsonValueKind.String?commit.GetString()??"":"local-build";
        Require(id=="local-build"||Regex.IsMatch(id,@"\A[0-9a-f]{40}\z"),"Invalid source commit.");
        return new(id,"local",parts.ToArray(),review.ValueKind==JsonValueKind.Null?"ESP32 interface-only diagnostic candidate":"ESP32 reviewed development candidate",false,true);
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
        if(id.Runtime)
        {
            Require(B("synthetic_only"),"WP54 must be synthetic-only.");
            Require(proof!=null,"WP54 requires online verification against the official consolidated GitHub release. Download & validate from Releases or open its exact local ZIP while online.");
            Require(proof!.Tag==id.Tag&&proof.Commit==id.Commit&&proof.RunId==id.RunId&&proof.Attempt==id.Attempt&&proof.ZipBytes==zip.Length&&proof.ZipHash==zipHash,"WP54 ZIP does not match the official validated release digest and run.");
        }
        var result=ReadParts(entries,r);
        ValidatePartitions(r,result);
        using var evidence=JsonDocument.Parse(ReadEntry(entries["composition-evidence.json"],32768));var e=evidence.RootElement;UniqueJson(e);
        int E(string k)=>e.GetProperty(k).GetInt32();bool EB(string k)=>e.GetProperty(k).GetBoolean();
        Require(E("forced_anchors")==0&&!EB("hardware_qualification")&&E("binary_bytes")==result[3].Data.Length&&e.GetProperty("binary_sha256").GetString()==result[3].Hash,"Composition mismatch.");
        string version=id.Runtime?"WP54":"WP53";
        if(id.Runtime)
        {
            int rev=r.TryGetProperty("development_revision",out var rv)?rv.GetInt32():54;
            int evidenceRev=e.TryGetProperty("development_revision",out var er)?er.GetInt32():54;
            Require(rev==evidenceRev&&rev==proof!.Revision,"Runtime revision mismatch between gate, manifest and composition.");
            version=ReleaseClient.VersionFromName(r.TryGetProperty("name",out var nm)?nm.GetString():null)??$"WP{rev}";
            if(proof!.Version!=null){
                Require(S("release_protocol")=="wp54-runtime-v1"&&S("firmware_version")==proof.Version&&ReleaseClient.ParseTimestamp(S("build_completed_utc"))==proof.BuildTime&&ReleaseClient.ParseTimestamp(e.GetProperty("build_completed_utc").GetString())==proof.BuildTime,"Verified firmware identity mismatch.");
                version=proof.Version;
            }
            Require(E("machine_driver_symbols")==0&&E("project_machine_driver_sources")==0&&E("runtime_tasks")>0&&E("synthetic_controller_headers")>0&&EB("synthetic_only"),"WP54 runtime composition mismatch.");
            Require(result[3].Data.AsSpan().IndexOf("GAGGIA WP54 RUNTIME USB BENCH - MACHINE DISCONNECTED"u8)>=0,"WP54 bench identity missing.");
        }
        else Require(E("project_machine_sources")==0&&E("machine_symbols")==0,"WP53 composition mismatch.");
        var units=e.GetProperty("translation_units");Require(units.GetArrayLength()==1&&units[0].GetString()=="src/main.cpp","Unexpected source composition.");
        _=ReadEntry(entries["README.txt"],8192);
        return new(id.Commit,id.RunId+"-"+id.Attempt,result.ToArray(),id.Runtime?version+" verified synthetic runtime USB bench"+(proof!.BuildTime is DateTimeOffset t?" | Built "+ReleaseClient.LocalTimestamp(t,TimeZoneInfo.Local):""):"WP53 isolated passive USB bench");
    }
    // Evidence is bound to this release by its independently fetched digest;
    // the build's file hashes are informational, never a flasher allowlist.
    internal static (string Hash,int Bytes) ValidateNextWebEvidence(byte[] bytes,string tag,string commit,string version)
    {
        Require(ReleaseClient.IsRuntimeTag(tag)&&ValidWebVersion(version),"Invalid web release metadata.");
        using var doc=JsonDocument.Parse(bytes);var e=doc.RootElement;UniqueJson(e);
        var suffix=tag["gaggia-wp54-validated-".Length..].Split('-');
        Require(e.GetProperty("schema_version").GetInt32()==1&&e.GetProperty("source_commit").GetString()==commit&&e.GetProperty("run_id").GetString()==suffix[0]&&e.GetProperty("run_attempt").GetString()==suffix[1],"Web inspection provenance mismatch.");
        Require(!e.GetProperty("physical_authority").GetBoolean()&&!e.GetProperty("hardware_qualified").GetBoolean(),"Not an isolated web candidate.");
        string hash=e.GetProperty("firmware_sha256").GetString()??"";int size=e.GetProperty("partition_budget").GetProperty("binary_bytes").GetInt32();
        Require(IsHash(hash)&&size>24&&size<=0x3f0000,"Invalid inspected application.");return (hash,size);
    }
    internal static void ValidateWebProof(WebProof? proof,string tag,string commit,int zipBytes,string zipHash)
    {
        Require(proof!=null,"Web candidate requires online validation against its official GitHub release.");
        Require(proof!.Tag==tag&&proof.Commit==commit&&proof.ZipBytes==zipBytes&&proof.ZipHash==zipHash&&IsHash(proof.DiagnosticsHash)&&IsHash(proof.EvidenceHash)&&ValidWebVersion(proof.Version)&&ReleaseClient.IsRuntimeTag(tag),"Web release proof mismatch.");
    }
    private static List<FlashPart> ReadParts(Dictionary<string,ZipArchiveEntry> entries,JsonElement r)
    {
        var parts=r.GetProperty("parts");Require(parts.GetArrayLength()==Regions.Length,"Wrong image count.");var result=new List<FlashPart>();
        foreach(var a in Regions)
        {
            var matches=parts.EnumerateArray().Where(p=>p.GetProperty("path").GetString()==a.Name).ToArray();Require(matches.Length==1,"Missing or duplicate image: "+a.Name);var p=matches[0];int size=p.GetProperty("bytes").GetInt32();string hash=p.GetProperty("sha256").GetString()??"";
            Require(p.GetProperty("offset").GetInt32()==a.Offset&&size>0&&size<=a.Max&&IsHash(hash),"Invalid image metadata: "+a.Name);
            if(a.Name is "partitions.bin" or "boot_app0.bin")Require(size==a.Max,"Unexpected fixed region length: "+a.Name);
            var bytes=ReadEntry(entries[a.Name],a.Max);Require(bytes.Length==size&&Sha(bytes)==hash,"Image checksum mismatch: "+a.Name);result.Add(new(a.Name,a.Offset,bytes,hash));
        }
        Image(result[0].Data,"Bootloader");Image(result[3].Data,"Application");
        // This package writes app0, not app1. The OTA selector must select app0.
        // ESP-IDF initial selector uses sequence 1 with the CRC of the sequence;
        // the other selector entry must be inactive (erased or sequence zero).
        var selector=result[2].Data;Require(BinaryPrimitives.ReadUInt32LittleEndian(selector.AsSpan(0,4))==1&&BinaryPrimitives.ReadUInt32LittleEndian(selector.AsSpan(28,4))==0x4743989a&&(BinaryPrimitives.ReadUInt32LittleEndian(selector.AsSpan(4096,4)) is 0 or uint.MaxValue)&&selector.AsSpan(4100,28).ToArray().All(b=>b==0xff),"OTA selector must initialize app0.");
        return result;
    }
    // Check the actual binary table, including every range and flash-sector boundary.
    // A manifest cannot override offsets or expand an application beyond its slot.
    private static void ValidatePartitions(JsonElement r,List<FlashPart> parts)
    {
        byte[] table=parts[1].Data;var partitions=r.GetProperty("partitions");int index=0;uint appCapacity=0;bool ota=false;var ranges=new List<(uint Start,uint End)>();var names=new HashSet<string>(StringComparer.Ordinal);
        foreach(var p in partitions.EnumerateArray())
        {
            Require(index+32<=table.Length-32,"Partition table too long.");var row=table.AsSpan(index,32);Require(row[0]==0xaa&&row[1]==0x50,"Invalid partition entry.");string name=Encoding.ASCII.GetString(row.Slice(12,16)).TrimEnd('\0');
            uint U(int i)=>BinaryPrimitives.ReadUInt32LittleEndian(table.AsSpan(index+i,4));uint offset=U(4),size=U(8),flags=U(28);
            Require(p.GetProperty("name").GetString()==name&&p.GetProperty("type").GetInt32()==row[2]&&p.GetProperty("subtype").GetInt32()==row[3]&&p.GetProperty("offset").GetUInt32()==offset&&p.GetProperty("size").GetUInt32()==size&&p.GetProperty("flags").GetUInt32()==flags,"Partition manifest mismatch.");
            Require(name.Length>0&&names.Add(name)&&offset>=0x9000&&offset<0x400000&&size>0&&size<=0x400000-offset&&offset%0x1000==0&&size%0x1000==0&&flags==0,"Invalid partition range, flags or name.");uint end=offset+size;
            Require(ranges.All(x=>end<=x.Start||offset>=x.End),"Overlapping partitions.");ranges.Add((offset,end));
            if(row[2]==0)Require(offset%0x10000==0,"Application partition alignment invalid.");
            if(row[2]==0&&row[3]==0x10&&offset==0x10000)appCapacity=size;
            if(row[2]==1&&row[3]==0&&offset==0xe000&&size==0x2000)ota=true;
            index+=32;
        }
        Require(index>0&&table[index]==0xeb&&table[index+1]==0xeb&&appCapacity>0&&parts[3].Data.Length<=appCapacity&&ota,"Missing compatible application or OTA selection partition, or application exceeds slot.");
        Require(MD5.HashData(table.AsSpan(0,index)).AsSpan().SequenceEqual(table.AsSpan(index+16,16)),"Partition MD5 mismatch.");
        Require(table.AsSpan(index+32).ToArray().All(b=>b==0xff),"Unexpected data after partition table.");
    }
    private static FirmwarePackage LoadWeb(byte[] zip,Dictionary<string,ZipArchiveEntry> entries,JsonElement r,PackageIdentity id,string? sidecar,string? expectedTag,WebProof? proof)
    {
        string S(string k)=>r.GetProperty(k).GetString()??"";int N(string k)=>r.GetProperty(k).GetInt32();bool B(string k)=>r.GetProperty(k).GetBoolean();
        string hash=Sha(zip);ValidateWebProof(proof,id.Tag,id.Commit,zip.Length,hash);
        string version=proof!.Version!;
        Require(expectedTag==id.Tag&&sidecar!=null&&Regex.IsMatch(sidecar,@"\A"+hash+@"[ \t]+\*?"+Regex.Escape(WebAssetForTag(id.Tag,version))+@"\r?\n?\z"),"Web release tag or ZIP checksum mismatch.");
        Require(S("firmware_version")==version&&S("release_protocol")=="wp60-web-usb-candidate-v1","Unsupported web version or protocol.");
        Require(S("chip")=="esp32"&&N("flash_size_bytes")==4194304&&S("flash_mode")=="dio"&&N("flash_frequency_hz")==40000000&&N("monitor_baud")==115200,"Unsupported web target.");
        Require(!B("machine_firmware")&&!B("hardware_qualified")&&B("requires_isolated_usb_module")&&!B("automatic_erase")&&B("synthetic_only"),"Unsupported web safety classification.");
        var evidence=ReadEntry(entries["composition-evidence.json"],32768);Require(Sha(evidence)==proof.EvidenceHash,"ZIP inspection differs from official diagnostics.");
        var (approvedHash,approvedBytes)=ValidateNextWebEvidence(evidence,id.Tag,id.Commit,version);
        var result=ReadParts(entries,r);ValidatePartitions(r,result);
        Require(result[3].Data.Length==approvedBytes&&result[3].Hash==approvedHash,"Web application differs from release diagnostics.");
        Require(result[3].Data.AsSpan().IndexOf("WEB USB CANDIDATE - MACHINE DISCONNECTED"u8)>=0&&result[3].Data.AsSpan().IndexOf("USB-ONLY SYNTHETIC WEB TEST"u8)>=0,"Web isolation identity markers missing.");
        _=ReadEntry(entries["README.txt"],8192);
        return new(id.Commit,id.RunId+"-"+id.Attempt,result.ToArray(),version+" verified synthetic web USB candidate",true);
    }
    internal void Stage(string dir)
    {
        Directory.CreateDirectory(dir);foreach(var p in Parts){Require(Sha(p.Data)==p.Hash,"In-memory image changed.");using var f=new FileStream(Path.Combine(dir,p.Name),FileMode.CreateNew,FileAccess.Write,FileShare.None);f.Write(p.Data);}
    }
}
