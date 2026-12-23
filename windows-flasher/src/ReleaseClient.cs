using System.Net.Http;
using System.IO.Compression;
using System.Globalization;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace Gaggia.Flasher;
internal sealed record ReleaseItem(string Tag,string Label,DateTimeOffset? Timestamp=null,bool Web=false,string? WebVersion=null){public override string ToString()=>Label;}
internal sealed record OperationalRelease(string Tag,string Commit,DateTimeOffset Timestamp,long Bytes,string? Digest)
{
    public override string ToString()=> $"{(Tag.StartsWith("gaggia-operational-v1-",StringComparison.Ordinal)?"Operational v1":"RC10 R3 operational")} | {ReleaseClient.LocalTimestamp(Timestamp,TimeZoneInfo.Local)} | {Commit[..12]} | {Tag}";
}
internal static class ReleaseClient
{
    private const string Api="https://api.github.com/repos/drinnird/Gaggia/releases";
    private const string Assets="https://github.com/drinnird/Gaggia/releases/download/";
    private static readonly HttpClient Http=new(){Timeout=TimeSpan.FromSeconds(60)};
    static ReleaseClient(){Http.DefaultRequestHeaders.UserAgent.ParseAdd("GaggiaFlasher/1.0");Http.DefaultRequestHeaders.Accept.ParseAdd("application/vnd.github+json");}
    internal static bool IsRuntimeTag(string tag)=>Regex.IsMatch(tag,@"\Agaggia-wp54-validated-[0-9]{1,20}-[0-9]{1,10}\z");
    internal static bool IsPassiveTag(string tag)=>Regex.IsMatch(tag,@"\Agaggia-wp53-passive-[0-9]{1,20}-[0-9]{1,10}\z");
    private static async Task<byte[]> Get(string url,int limit,CancellationToken token)
    {
        using var response=await Http.GetAsync(url,HttpCompletionOption.ResponseHeadersRead,token);
        if(response.StatusCode==System.Net.HttpStatusCode.NotFound)throw new InvalidDataException("Public firmware release or asset not found. Refresh the build list, or check that the firmware publishing workflow completed.");
        response.EnsureSuccessStatusCode();FirmwarePackage.Require(response.Content.Headers.ContentLength is null||response.Content.Headers.ContentLength<=limit,"Download exceeds limit.");
        using var stream=await response.Content.ReadAsStreamAsync(token);using var ms=new MemoryStream();byte[] buffer=new byte[8192];int n;
        while((n=await stream.ReadAsync(buffer.AsMemory(),token))>0){FirmwarePackage.Require(ms.Length+n<=limit,"Download exceeds limit.");ms.Write(buffer,0,n);}return ms.ToArray();
    }
    private static JsonElement Asset(JsonElement release,string name)
    {
        var a=release.GetProperty("assets").EnumerateArray().Where(x=>x.GetProperty("name").GetString()==name).ToArray();FirmwarePackage.Require(a.Length==1&&a[0].GetProperty("state").GetString()=="uploaded","Missing official release asset: "+name);return a[0];
    }
    private static string Digest(JsonElement a)
    {
        string d=a.TryGetProperty("digest",out var v)?v.GetString()??"":"";FirmwarePackage.Require(d.StartsWith("sha256:",StringComparison.Ordinal)&&FirmwarePackage.IsHash(d[7..]),"GitHub asset SHA-256 unavailable. Cannot verify this release asset.");return d[7..];
    }
    private static void CheckAsset(JsonElement a,byte[] bytes){FirmwarePackage.Require(a.GetProperty("size").GetInt64()==bytes.LongLength&&Digest(a)==FirmwarePackage.Sha(bytes),"GitHub asset digest/size mismatch.");}
    private static string Url(string tag,string asset)=>Assets+tag+"/"+asset;
    internal static string? VersionFromName(string? name)
    {
        var m=Regex.Match(name??"",@"(?:\A|\s)(WP[0-9]{1,4}(?:\.[0-9]{1,3})?(?: RC[0-9]{1,3}(?:\.[0-9]{1,3}){0,2}(?:-[A-Za-z0-9]+(?:[.-][A-Za-z0-9]+)*)?)?)(?:\s|\z)",RegexOptions.CultureInvariant);
        return m.Success?m.Groups[1].Value:null;
    }
    internal static DateTimeOffset? ParseTimestamp(string? text)
    {
        if(text==null||!Regex.IsMatch(text,@"\A[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}(?:\.[0-9]{1,7})?(?:Z|[+-][0-9]{2}:[0-9]{2})\z"))return null;
        return DateTimeOffset.TryParse(text,CultureInfo.InvariantCulture,DateTimeStyles.None,out var value)?value:null;
    }
    internal static string LocalTimestamp(DateTimeOffset value,TimeZoneInfo zone)
    {
        var local=TimeZoneInfo.ConvertTime(value,zone);
        return local.ToString("MMM d, yyyy, h:mm tt 'UTC'zzz",CultureInfo.GetCultureInfo("en-US"));
    }
    internal static async Task<ReleaseItem[]> List(CancellationToken token)
    {
        var found=new List<ReleaseItem>();
        for(int page=1;page<=5;page++)
        {
            var bytes=await Get($"{Api}?per_page=30&page={page}",2*1024*1024,token);using var doc=JsonDocument.Parse(bytes);
            foreach(var r in doc.RootElement.EnumerateArray())
            {
                if(r.GetProperty("draft").GetBoolean()||!r.GetProperty("prerelease").GetBoolean())continue;string tag=r.GetProperty("tag_name").GetString()??"";
                bool runtime=IsRuntimeTag(tag);if(!runtime&&!IsPassiveTag(tag))continue;
                var names=r.GetProperty("assets").EnumerateArray().Select(x=>x.GetProperty("name").GetString()).ToArray();string name=runtime?FirmwarePackage.RuntimeAssetName:FirmwarePackage.AssetName;
                if(!names.Contains(name)||!names.Contains(name+".sha256")||(runtime&&!names.Contains(FirmwarePackage.GateAssetName)))continue;
                string version=runtime?(VersionFromName(r.TryGetProperty("name",out var title)?title.GetString():null)??"WP54"):"WP53";
                DateTimeOffset? built=null;bool verified=false;
                if(runtime)
                {
                    try
                    {
                        var fw=Asset(r,FirmwarePackage.RuntimeAssetName);var ga=Asset(r,FirmwarePackage.GateAssetName);
                        string dn="Gaggia-diagnostics-"+tag["gaggia-wp54-validated-".Length..]+".zip";
                        var bytesGate=await Get(Url(tag,FirmwarePackage.GateAssetName),32768,token);CheckAsset(ga,bytesGate);
                        var proof=ParseGate(bytesGate,tag,Digest(fw),fw.GetProperty("size").GetInt32(),dn,Digest(Asset(r,dn)));
                        if(proof.Version!=null){version=proof.Version;built=proof.BuildTime;verified=true;}
                    }
                    catch(Exception ex) when(ex is HttpRequestException or InvalidDataException or JsonException or KeyNotFoundException or InvalidOperationException or FormatException)
                    { /* Listing is not authorization. Download still requires the full gate. */ }
                }
                var stamp=built??ParseTimestamp(r.GetProperty("published_at").GetString());
                var date=stamp.HasValue?LocalTimestamp(stamp.Value,TimeZoneInfo.Local):"time unavailable";
                var kind=runtime?(verified?"verified bench":"release label; validate ZIP"):"isolated passive";
                if(runtime)foreach(var assetName in names)
                {
                    var webVersion=FirmwarePackage.WebVersionFromAsset(assetName);
                    if(webVersion!=null&&names.Contains(assetName+".sha256"))found.Add(new(tag,$"{webVersion} | WEB USB candidate; validate ZIP | {date} | {tag}",stamp,true,webVersion));
                }
                found.Add(new(tag,$"{version} | {kind} | {(built.HasValue?"Built":"Published")} {date} | {tag}",stamp));
            }
            if(doc.RootElement.GetArrayLength()<30)break;
        }
        return found.OrderByDescending(x=>x.Timestamp??DateTimeOffset.MinValue).ToArray();
    }
    // Operational releases are normal public GitHub assets. No login, PAT,
    // Actions API download, or external artifact proxy is used.
    internal static OperationalRelease? ParseOperationalRelease(JsonElement r)
    {
        if(r.GetProperty("draft").GetBoolean())return null;
        string tag=r.GetProperty("tag_name").GetString()??"";
        if(!Regex.IsMatch(tag,@"\Agaggia-operational-(?:v1-)?[0-9]{1,20}-[0-9]{1,10}\z"))return null;
        string prefix=tag.StartsWith("gaggia-operational-v1-",StringComparison.Ordinal)?"Gaggia Operational Firmware v1 | ":"RC10 R3 operational | ";
        string title=r.GetProperty("name").GetString()??"";
        if(!title.StartsWith(prefix,StringComparison.Ordinal))return null;
        string commit=title[prefix.Length..];
        if(!Regex.IsMatch(commit,@"\A[0-9a-f]{40}\z"))return null;
        var stamp=ParseTimestamp(r.GetProperty("published_at").GetString());
        if(stamp is null)return null;
        var assets=r.GetProperty("assets").EnumerateArray().Where(a=>a.GetProperty("name").GetString()==ActionsClient.InnerName).ToArray();
        if(assets.Length!=1||assets[0].GetProperty("state").GetString()!="uploaded")return null;
        var asset=assets[0];long size=asset.GetProperty("size").GetInt64();
        if(size<=0||size>FirmwarePackage.MaxZip)return null;
        // GitHub may omit asset digests. The four embedded image hashes are
        // always checked by LoadOperational; verify the outer hash when supplied.
        string? digest=asset.TryGetProperty("digest",out var d)&&d.ValueKind==JsonValueKind.String?d.GetString():null;
        if(!string.IsNullOrEmpty(digest)){
            if(!digest.StartsWith("sha256:",StringComparison.Ordinal)||!FirmwarePackage.IsHash(digest[7..]))return null;
            digest=digest[7..];
        }else digest=null;
        return new(tag,commit,stamp.Value,size,digest);
    }
    internal static async Task<OperationalRelease[]> ListOperational(CancellationToken token)
    {
        var found=new List<OperationalRelease>();
        for(int page=1;page<=5;page++){
            using var doc=JsonDocument.Parse(await Get($"{Api}?per_page=30&page={page}",2*1024*1024,token));
            foreach(var entry in doc.RootElement.EnumerateArray()){
                var item=ParseOperationalRelease(entry);if(item!=null)found.Add(item);
            }
            if(found.Count>=15||doc.RootElement.GetArrayLength()<30)break;
        }
        return found.OrderByDescending(x=>x.Timestamp).Take(15).ToArray();
    }
    internal static FirmwarePackage ValidateOperationalDownload(OperationalRelease item,byte[] bytes)
    {
        FirmwarePackage.Require(bytes.LongLength==item.Bytes&&(item.Digest==null||FirmwarePackage.Sha(bytes)==item.Digest),"Firmware download size or checksum mismatch. Refresh and retry.");
        var p=FirmwarePackage.LoadOperational(bytes);
        FirmwarePackage.Require(p.Commit==item.Commit,"Firmware source commit differs from the release label.");
        return p with {Run=item.Tag["gaggia-operational-".Length..].Replace("v1-","").Replace('-','/')};
    }
    internal static async Task<FirmwarePackage> DownloadOperational(OperationalRelease item,CancellationToken token)
    {
        // The list is obtained from the fixed public repository. Construct the
        // official asset URL locally, rather than trusting arbitrary URL fields.
        FirmwarePackage.Require(Regex.IsMatch(item.Tag,@"\Agaggia-operational-(?:v1-)?[0-9]{1,20}-[0-9]{1,10}\z"),"Invalid operational release tag.");
        return ValidateOperationalDownload(item,await Get(Url(item.Tag,ActionsClient.InnerName),FirmwarePackage.MaxZip,token));
    }
    // Pure gate parser. Its input must have been independently matched to the
    // GitHub API asset digests by the caller, never extracted from a local ZIP.
    internal static RuntimeProof ParseGate(byte[] gate,string tag,string zipHash,int zipSize,string diagnosticsName,string diagnosticsHash)
    {
        using var doc=JsonDocument.Parse(gate);var g=doc.RootElement;FirmwarePackage.UniqueJson(g);
        string S(string k)=>g.GetProperty(k).GetString()??"";int N(string k)=>g.GetProperty(k).GetInt32();bool B(string k)=>g.GetProperty(k).GetBoolean();
        string run=S("run_id"),attempt=S("run_attempt"),commit=S("commit");
        FirmwarePackage.Require(IsRuntimeTag(tag)&&tag==$"gaggia-wp54-validated-{run}-{attempt}"&&S("tag")==tag&&Regex.IsMatch(commit,@"\A[0-9a-f]{40}\z"),"Invalid gate run identity.");
        FirmwarePackage.Require(N("schema_version")==1&&S("kind")=="gaggia-wp54-validated-runtime"&&S("repository")=="drinnird/Gaggia"&&S("branch")=="esp32-firmware"&&S("overall")=="PASS"&&N("mandatory_stages")==71&&!B("machine_firmware")&&!B("hardware_qualified")&&B("requires_isolated_usb_module"),"WP54 mandatory release gate is missing or failed.");
        FirmwarePackage.Require(S("firmware_asset")==FirmwarePackage.RuntimeAssetName&&FirmwarePackage.IsHash(zipHash)&&S("firmware_sha256")==zipHash&&N("firmware_bytes")==zipSize&&zipSize>0&&zipSize<=FirmwarePackage.MaxZip,"Gate firmware digest mismatch.");
        FirmwarePackage.Require(diagnosticsName==$"Gaggia-diagnostics-{run}-{attempt}.zip"&&S("diagnostics_asset")==diagnosticsName&&FirmwarePackage.IsHash(diagnosticsHash)&&S("diagnostics_sha256")==diagnosticsHash,"Gate diagnostics asset mismatch.");
        int revision=g.TryGetProperty("development_revision",out var dr)?dr.GetInt32():54;
        string? version=null;DateTimeOffset? built=null;
        if(g.TryGetProperty("firmware_version",out var fv)){
            version=fv.GetString();FirmwarePackage.Require(version!=null&&VersionFromName(version)==version,"Invalid firmware version.");
            FirmwarePackage.Require(Regex.Match(version!,@"^WP([0-9]+)").Groups[1].Value==revision.ToString(CultureInfo.InvariantCulture),"Version/revision mismatch.");
            built=ParseTimestamp(S("build_completed_utc"));FirmwarePackage.Require(built.HasValue&&built.Value.Offset==TimeSpan.Zero,"Invalid UTC build time.");
        }
        FirmwarePackage.Require(revision>=54&&revision<=9999&&(revision<60||(version!=null&&S("release_protocol")=="wp54-runtime-v1")),"Unsupported runtime revision metadata or release protocol.");
        return new(tag,commit,run,attempt,zipHash,zipSize,revision,version,built);
    }
    private static async Task<FirmwarePackage> LoadRuntime(string tag,byte[]? local,CancellationToken token)
    {
        FirmwarePackage.Require(IsRuntimeTag(tag),"WP54 must use consolidated validated tag.");
        using var doc=JsonDocument.Parse(await Get(Api+"/tags/"+tag,2*1024*1024,token));var r=doc.RootElement;
        FirmwarePackage.Require(!r.GetProperty("draft").GetBoolean()&&r.GetProperty("prerelease").GetBoolean()&&r.GetProperty("tag_name").GetString()==tag,"Unexpected official prerelease identity.");
        var fw=Asset(r,FirmwarePackage.RuntimeAssetName);var gateAsset=Asset(r,FirmwarePackage.GateAssetName);var sumAsset=Asset(r,FirmwarePackage.RuntimeAssetName+".sha256");
        string hash=Digest(fw);int size=fw.GetProperty("size").GetInt32();FirmwarePackage.Require(size>0&&size<=FirmwarePackage.MaxZip,"Official ZIP size is unsupported.");
        // The run ID is derived only from the validated tag pattern.
        string diagnosticsName="Gaggia-diagnostics-"+tag["gaggia-wp54-validated-".Length..]+".zip";var diagnostics=Asset(r,diagnosticsName);
        var gate=await Get(Url(tag,FirmwarePackage.GateAssetName),32768,token);CheckAsset(gateAsset,gate);
        var proof=ParseGate(gate,tag,hash,size,diagnosticsName,Digest(diagnostics));
        var checksum=await Get(Url(tag,FirmwarePackage.RuntimeAssetName+".sha256"),1024,token);CheckAsset(sumAsset,checksum);
        var zip=local??await Get(Url(tag,FirmwarePackage.RuntimeAssetName),FirmwarePackage.MaxZip,token);CheckAsset(fw,zip);
        return FirmwarePackage.Load(zip,Encoding.ASCII.GetString(checksum),tag,proof);
    }
    private static async Task<FirmwarePackage> LoadWeb(string tag,byte[]? local,CancellationToken token,string? version=null)
    {
        FirmwarePackage.Require(IsRuntimeTag(tag),"Unexpected web release tag.");string asset=FirmwarePackage.WebAssetForTag(tag,version);
        using var doc=JsonDocument.Parse(await Get(Api+"/tags/"+tag,2*1024*1024,token));var r=doc.RootElement;
        FirmwarePackage.Require(!r.GetProperty("draft").GetBoolean()&&r.GetProperty("prerelease").GetBoolean()&&r.GetProperty("tag_name").GetString()==tag,"Unexpected web prerelease identity.");
        var legacy=Asset(r,FirmwarePackage.RuntimeAssetName);var gateAsset=Asset(r,FirmwarePackage.GateAssetName);
        string dn="Gaggia-diagnostics-"+tag["gaggia-wp54-validated-".Length..]+".zip";string dh=Digest(Asset(r,dn));
        var gate=await Get(Url(tag,FirmwarePackage.GateAssetName),32768,token);CheckAsset(gateAsset,gate);
        var verified=ParseGate(gate,tag,Digest(legacy),legacy.GetProperty("size").GetInt32(),dn,dh);
        // Actions artifact ZIP and release diagnostics ZIP may have different container bytes.
        // Verify the actual release archive against the gate, then compare its inspected evidence.
        var diagnosticsAsset=Asset(r,dn);var diagnostics=await Get(Url(tag,dn),32*1024*1024,token);CheckAsset(diagnosticsAsset,diagnostics);
        using var archive=new ZipArchive(new MemoryStream(diagnostics,false),ZipArchiveMode.Read);
        var evidenceEntries=archive.Entries.Where(e=>e.FullName=="sdk_web_candidate_evidence.json").ToArray();
        FirmwarePackage.Require(evidenceEntries.Length==1&&evidenceEntries[0].Length is >0 and <=32768,"Missing or duplicate web inspection evidence in official diagnostics.");
        using var evidenceStream=evidenceEntries[0].Open();var evidence=FirmwarePackage.BoundedRead(evidenceStream,32768);FirmwarePackage.ValidateNextWebEvidence(evidence,tag,verified.Commit,version!);
        var fw=Asset(r,asset);var sum=Asset(r,asset+".sha256");
        var checksum=await Get(Url(tag,asset+".sha256"),1024,token);CheckAsset(sum,checksum);
        var zip=local??await Get(Url(tag,asset),FirmwarePackage.MaxZip,token);CheckAsset(fw,zip);
        var proof=new WebProof(tag,verified.Commit,Digest(fw),fw.GetProperty("size").GetInt32(),dh,FirmwarePackage.Sha(evidence),version);
        return FirmwarePackage.Load(zip,Encoding.ASCII.GetString(checksum),tag,webProof:proof);
    }
    internal static async Task<FirmwarePackage> Download(ReleaseItem item,CancellationToken token)
    {
        if(item.Web)return await LoadWeb(item.Tag,null,token,item.WebVersion);
        if(IsRuntimeTag(item.Tag))return await LoadRuntime(item.Tag,null,token);
        FirmwarePackage.Require(IsPassiveTag(item.Tag),"Unexpected release tag.");string url=Url(item.Tag,FirmwarePackage.AssetName);
        string checksum=Encoding.ASCII.GetString(await Get(url+".sha256",1024,token));return FirmwarePackage.Load(await Get(url,FirmwarePackage.MaxZip,token),checksum,item.Tag);
    }
    internal static async Task<FirmwarePackage> LoadLocal(byte[] zip,CancellationToken token)
    {
        var id=FirmwarePackage.Identify(zip);return id.Web?await LoadWeb(id.Tag,zip,token,id.Version):id.Runtime?await LoadRuntime(id.Tag,zip,token):FirmwarePackage.Load(zip);
    }
}
