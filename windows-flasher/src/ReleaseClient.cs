using System.Net.Http;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace Gaggia.Flasher;
internal sealed record ReleaseItem(string Tag, string Label) { public override string ToString() => Label; }
internal static class ReleaseClient
{
    private static readonly HttpClient Http = new() { Timeout = TimeSpan.FromSeconds(60) };
    static ReleaseClient() { Http.DefaultRequestHeaders.UserAgent.ParseAdd("GaggiaFlasher/1.0"); }
    private static async Task<byte[]> Get(string url, int limit, CancellationToken token)
    {
        using var response = await Http.GetAsync(url, HttpCompletionOption.ResponseHeadersRead, token);
        response.EnsureSuccessStatusCode();
        FirmwarePackage.Require(response.Content.Headers.ContentLength is null || response.Content.Headers.ContentLength <= limit, "Download exceeds limit.");
        using var stream = await response.Content.ReadAsStreamAsync(token); using var ms = new MemoryStream(); byte[] buffer = new byte[8192]; int n;
        while ((n = await stream.ReadAsync(buffer.AsMemory(), token)) > 0) { FirmwarePackage.Require(ms.Length + n <= limit, "Download exceeds limit."); ms.Write(buffer, 0, n); }
        return ms.ToArray();
    }
    internal static async Task<ReleaseItem[]> List(CancellationToken token)
    {
        var found = new List<ReleaseItem>();
        for (int page=1; page<=5; page++)
        {
            var bytes = await Get($"https://api.github.com/repos/drinnird/Gaggia/releases?per_page=30&page={page}", 2*1024*1024, token);
            using var doc = JsonDocument.Parse(bytes);
            foreach (var r in doc.RootElement.EnumerateArray())
            {
                if (r.GetProperty("draft").GetBoolean() || !r.GetProperty("prerelease").GetBoolean()) continue;
                var tag = r.GetProperty("tag_name").GetString() ?? "";
                if (!Regex.IsMatch(tag, @"\Agaggia-wp53-passive-[0-9]{1,20}-[0-9]{1,10}\z")) continue;
                var assets = r.GetProperty("assets").EnumerateArray().Select(x => x.GetProperty("name").GetString()).ToArray();
                if (!assets.Contains(FirmwarePackage.AssetName) || !assets.Contains(FirmwarePackage.AssetName+".sha256")) continue;
                found.Add(new(tag, tag + "  |  " + r.GetProperty("published_at").GetString()));
            }
            if (doc.RootElement.GetArrayLength()<30) break;
        }
        return found.ToArray();
    }
    internal static async Task<FirmwarePackage> Download(ReleaseItem item, CancellationToken token)
    {
        FirmwarePackage.Require(Regex.IsMatch(item.Tag, @"\Agaggia-wp53-passive-[0-9]{1,20}-[0-9]{1,10}\z"), "Unexpected release tag.");
        string url = $"https://github.com/drinnird/Gaggia/releases/download/{item.Tag}/{FirmwarePackage.AssetName}";
        string sidecar = Encoding.ASCII.GetString(await Get(url+".sha256", 1024, token));
        return FirmwarePackage.Load(await Get(url, FirmwarePackage.MaxZip, token), sidecar, item.Tag);
    }
}
