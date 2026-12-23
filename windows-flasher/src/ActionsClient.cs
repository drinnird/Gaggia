using System.Globalization;
using System.IO.Compression;
using System.Net;
using System.Net.Http;
using System.Net.Http.Headers;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace Gaggia.Flasher;

internal sealed record OperationalRun(long Id,int Attempt,string Commit,DateTimeOffset Timestamp);
internal sealed record OperationalArtifact(OperationalRun Run,long Id,long Bytes,string Digest)
{
    public override string ToString()=> $"RC10 R3 operational | {ReleaseClient.LocalTimestamp(Run.Timestamp,TimeZoneInfo.Local)} | {Run.Commit[..12]} | run {Run.Id}/{Run.Attempt}";
}

// This client accepts only artifacts from the dedicated operational workflow,
// not generic Actions ZIPs, diagnostic reports or the legacy release gate.
internal static class ActionsClient
{
    internal const string Api="https://api.github.com/repos/drinnird/Gaggia";
    internal const string Workflow=".github/workflows/gaggia-operational-firmware.yml";
    internal const string InnerName="Gaggia-operational-firmware.zip";
    private static readonly HttpClient Http=new(new HttpClientHandler{AllowAutoRedirect=false}){Timeout=TimeSpan.FromSeconds(90)};
    internal static string ArtifactName(OperationalRun r)=>FormattableString.Invariant($"Gaggia-operational-{r.Id}-{r.Attempt}");
    private static string S(JsonElement e,string key)=>e.ValueKind==JsonValueKind.Object&&e.TryGetProperty(key,out var v)&&v.ValueKind==JsonValueKind.String?v.GetString()??"":"";
    internal static OperationalRun? ParseRun(JsonElement r)
    {
        if((S(r,"path")!=Workflow&&S(r,"path")!=Workflow+"@refs/heads/esp32-firmware")||S(r,"head_branch")!="esp32-firmware"||S(r,"status")!="completed"||S(r,"conclusion")!="success"||S(r,"event") is not ("push" or "workflow_dispatch"))return null;
        if(S(r.GetProperty("head_repository"),"full_name")!="drinnird/Gaggia"||S(r.GetProperty("repository"),"full_name")!="drinnird/Gaggia")return null;
        long id=r.GetProperty("id").GetInt64();int attempt=r.GetProperty("run_attempt").GetInt32();string commit=S(r,"head_sha");
        var stamp=ReleaseClient.ParseTimestamp(S(r,"updated_at"));
        if(id<=0||attempt<=0||!Regex.IsMatch(commit,@"\A[0-9a-f]{40}\z")||stamp is null)return null;
        return new(id,attempt,commit,stamp.Value);
    }
    internal static OperationalArtifact? ParseArtifact(JsonElement a,OperationalRun r,DateTimeOffset now)
    {
        if(S(a,"name")!=ArtifactName(r)||a.GetProperty("expired").GetBoolean())return null;
        var expires=ReleaseClient.ParseTimestamp(S(a,"expires_at"));
        if(expires is null||expires<=now)return null;
        long id=a.GetProperty("id").GetInt64(),size=a.GetProperty("size_in_bytes").GetInt64();string digest=S(a,"digest");
        if(id<=0||size<=0||size>FirmwarePackage.MaxInspectionZip||!digest.StartsWith("sha256:",StringComparison.Ordinal)||!FirmwarePackage.IsHash(digest[7..]))return null;
        if(a.TryGetProperty("workflow_run",out var wr)&&wr.ValueKind!=JsonValueKind.Null)
        {
            if(wr.GetProperty("id").GetInt64()!=r.Id||S(wr,"head_branch")!="esp32-firmware"||S(wr,"head_sha")!=r.Commit)return null;
        }
        return new(r,id,size,digest[7..]);
    }
    private static HttpRequestMessage Request(string path,string token)
    {
        var req=new HttpRequestMessage(HttpMethod.Get,Api+path);
        req.Headers.UserAgent.ParseAdd("GaggiaFlasher/2.2");req.Headers.Accept.ParseAdd("application/vnd.github+json");
        req.Headers.Add("X-GitHub-Api-Version","2022-11-28");
        if(!string.IsNullOrEmpty(token))req.Headers.Authorization=new AuthenticationHeaderValue("Bearer",token);
        return req;
    }
    private static void CheckStatus(HttpResponseMessage r)
    {
        if(r.IsSuccessStatusCode)return;
        throw new InvalidDataException(r.StatusCode switch {
            HttpStatusCode.Unauthorized=>"GitHub token rejected. Check its expiration and paste a valid token.",
            HttpStatusCode.Forbidden=>"GitHub denied access or rate-limited the request. Use a token with Actions: Read access to drinnird/Gaggia.",
            HttpStatusCode.NotFound=>"Operational workflow or artifact not found, or token lacks repository access.",
            HttpStatusCode.Gone=>"The Actions artifact expired. Build the firmware again.",
            _=>$"GitHub request failed (HTTP {(int)r.StatusCode})."
        });
    }
    private static async Task<byte[]> Read(HttpResponseMessage r,int limit,CancellationToken token)
    {
        FirmwarePackage.Require(r.Content.Headers.ContentLength is null||r.Content.Headers.ContentLength<=limit,"Download exceeds limit.");
        using var stream=await r.Content.ReadAsStreamAsync(token);using var ms=new MemoryStream();byte[] b=new byte[8192];int n;
        while((n=await stream.ReadAsync(b.AsMemory(),token))>0){FirmwarePackage.Require(ms.Length+n<=limit,"Download exceeds limit.");ms.Write(b,0,n);}return ms.ToArray();
    }
    private static async Task<JsonDocument> Json(string path,string access,CancellationToken token)
    {
        using var req=Request(path,access);using var resp=await Http.SendAsync(req,HttpCompletionOption.ResponseHeadersRead,token);CheckStatus(resp);
        return JsonDocument.Parse(await Read(resp,2*1024*1024,token));
    }
    internal static async Task<OperationalArtifact[]> List(string access,CancellationToken token)
    {
        using var doc=await Json("/actions/workflows/gaggia-operational-firmware.yml/runs?branch=esp32-firmware&status=success&per_page=15",access,token);
        var found=new List<OperationalArtifact>();
        foreach(var entry in doc.RootElement.GetProperty("workflow_runs").EnumerateArray())
        {
            var r=ParseRun(entry);if(r==null)continue;
            using var a=await Json(FormattableString.Invariant($"/actions/runs/{r.Id}/artifacts?per_page=100"),access,token);
            var eligible=a.RootElement.GetProperty("artifacts").EnumerateArray().Select(x=>ParseArtifact(x,r,DateTimeOffset.UtcNow)).OfType<OperationalArtifact>().ToArray();
            if(eligible.Length==1)found.Add(eligible[0]);
        }
        return found.OrderByDescending(x=>x.Run.Timestamp).ThenByDescending(x=>x.Run.Id).ToArray();
    }
    internal static byte[] ExtractInner(byte[] outer)
    {
        FirmwarePackage.Require(outer.Length is >0 and <=FirmwarePackage.MaxInspectionZip,"Invalid Actions archive size.");
        using var z=new ZipArchive(new MemoryStream(outer,false),ZipArchiveMode.Read);
        var entries=z.Entries.Where(e=>e.FullName==InnerName).ToArray();
        FirmwarePackage.Require(entries.Length==1&&entries[0].Length is >0 and <=FirmwarePackage.MaxZip,"Missing, duplicate or oversized operational firmware ZIP in Actions artifact.");
        using var s=entries[0].Open();var inner=FirmwarePackage.BoundedRead(s,FirmwarePackage.MaxZip);
        FirmwarePackage.Require(inner.LongLength==entries[0].Length,"Inner firmware ZIP length mismatch.");return inner;
    }
    internal static FirmwarePackage ValidateDownload(OperationalArtifact a,byte[] outer)
    {
        FirmwarePackage.Require(outer.LongLength==a.Bytes&&FirmwarePackage.Sha(outer)==a.Digest,"Actions artifact SHA-256 or size mismatch.");
        var p=FirmwarePackage.LoadOperational(ExtractInner(outer));
        FirmwarePackage.Require(p.Commit==a.Run.Commit,"Firmware manifest does not match the GitHub source commit.");
        return p with {Run=FormattableString.Invariant($"{a.Run.Id}/{a.Run.Attempt}")};
    }
    internal static async Task<FirmwarePackage> Download(OperationalArtifact a,string access,CancellationToken token)
    {
        FirmwarePackage.Require(!string.IsNullOrWhiteSpace(access),"A GitHub Actions read token is required to download. Select Check operational builds again.");
        // Refresh identity, successful state and the exact attempt before download.
        using var r=await Json(FormattableString.Invariant($"/actions/runs/{a.Run.Id}"),access,token);
        var fresh=ParseRun(r.RootElement);
        FirmwarePackage.Require(fresh!=null&&fresh.Id==a.Run.Id&&fresh.Attempt==a.Run.Attempt&&fresh.Commit==a.Run.Commit,"Build changed since listing. Refresh operational builds.");
        using var m=await Json(FormattableString.Invariant($"/actions/artifacts/{a.Id}"),access,token);
        var meta=ParseArtifact(m.RootElement,fresh!,DateTimeOffset.UtcNow);
        FirmwarePackage.Require(meta!=null&&meta.Id==a.Id&&meta.Bytes==a.Bytes&&meta.Digest==a.Digest,"Artifact changed, expired or lacks a SHA-256 digest. Refresh builds.");
        using var req=Request(FormattableString.Invariant($"/actions/artifacts/{a.Id}/zip"),access);
        using var response=await Http.SendAsync(req,HttpCompletionOption.ResponseHeadersRead,token);
        if(response.IsSuccessStatusCode)return ValidateDownload(a,await Read(response,FirmwarePackage.MaxInspectionZip,token));
        if(response.StatusCode!=HttpStatusCode.Found){CheckStatus(response);throw new InvalidDataException("Unexpected artifact response.");}
        var location=response.Headers.Location;
        FirmwarePackage.Require(location is {IsAbsoluteUri:true}&&location.Scheme==Uri.UriSchemeHttps&&string.IsNullOrEmpty(location.UserInfo),"GitHub did not supply a secure download URL.");
        // GitHub returns a short-lived signed storage URL. Never send the token
        // there, follow further redirects, or expose the signed URL in errors.
        try
        {
            using var blobRequest=new HttpRequestMessage(HttpMethod.Get,location!);
            using var blob=await Http.SendAsync(blobRequest,HttpCompletionOption.ResponseHeadersRead,token);
            FirmwarePackage.Require(blob.IsSuccessStatusCode,$"Artifact storage download failed (HTTP {(int)blob.StatusCode}). Refresh and retry.");
            return ValidateDownload(a,await Read(blob,FirmwarePackage.MaxInspectionZip,token));
        }
        catch(HttpRequestException){throw new InvalidDataException("Artifact storage connection failed. Refresh and retry.");}
        catch(TaskCanceledException) when(!token.IsCancellationRequested){throw new InvalidDataException("Artifact storage download timed out. Refresh and retry.");}
    }
}
