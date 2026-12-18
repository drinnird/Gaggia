using System.IO.Compression;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace Gaggia.Flasher;

internal sealed record FlashPart(string Name, int Offset, byte[] Data, string Hash);
internal sealed record FirmwarePackage(string Commit, string Run, FlashPart[] Parts)
{
    internal const string AssetName = "Gaggia-WP53-Passive-USB-Bench.zip";
    internal const int MaxZip = 4 * 1024 * 1024;
    // Explicit allowlist of independently verified WP53 binary bytes. A new build
    // with different bytes requires a reviewed allowlist update; metadata alone
    // cannot grant authority to flash arbitrary machine firmware.
    private static readonly (string Name, int Offset, int Size, string Hash)[] Approved =
    [
        ("bootloader.bin", 0x1000, 17536, "3d234a7471f67b013686dabd4dee7c1fa915c9928463616a94bc9297acf1abf8"),
        ("partitions.bin", 0x8000, 3072, "148b959cbff1c38aa8e1d5c0ba9d612c54997b945e56a63f41223eef650653a1"),
        ("boot_app0.bin", 0xe000, 8192, "f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0"),
        ("firmware.bin", 0x10000, 269232, "f00cef0f7ec1c886fba5ece2e66d3f8374a1562a5d1c60d48b670f50b4f4672e")
    ];
    internal static string Sha(byte[] bytes) => Convert.ToHexString(SHA256.HashData(bytes)).ToLowerInvariant();
    internal static void Require(bool condition, string message) { if (!condition) throw new InvalidDataException(message); }
    internal static byte[] BoundedRead(Stream stream, int max)
    {
        using var ms = new MemoryStream(); var buf = new byte[8192]; int n;
        while ((n = stream.Read(buf, 0, buf.Length)) != 0) { Require(ms.Length + n <= max, "Input exceeds size limit."); ms.Write(buf, 0, n); }
        return ms.ToArray();
    }
    private static byte[] ReadEntry(ZipArchiveEntry entry, int max)
    {
        Require(entry.Length <= max && entry.Length > 0, "Invalid entry size: " + entry.FullName);
        using var s = entry.Open(); var bytes = BoundedRead(s, max);
        Require(bytes.LongLength == entry.Length, "ZIP length mismatch."); return bytes;
    }
    private static void UniqueJson(JsonElement e)
    {
        if (e.ValueKind == JsonValueKind.Object) { var names = new HashSet<string>(StringComparer.Ordinal); foreach (var p in e.EnumerateObject()) { Require(names.Add(p.Name), "Duplicate JSON member: " + p.Name); UniqueJson(p.Value); } }
        else if (e.ValueKind == JsonValueKind.Array) foreach (var item in e.EnumerateArray()) UniqueJson(item);
    }
    internal static FirmwarePackage Load(byte[] zip, string? sidecar = null, string? expectedTag = null)
    {
        Require(zip.Length is > 0 and <= MaxZip, "ZIP exceeds limit or is empty.");
        if (sidecar != null)
        {
            var m = Regex.Match(sidecar, @"\A([0-9a-fA-F]{64})[ \t]+\*?Gaggia-WP53-Passive-USB-Bench\.zip\r?\n?\z");
            Require(m.Success && m.Groups[1].Value.Equals(Sha(zip), StringComparison.OrdinalIgnoreCase), "Release ZIP checksum mismatch.");
        }
        using var z = new ZipArchive(new MemoryStream(zip, false), ZipArchiveMode.Read);
        var allowed = Approved.Select(x => x.Name).Concat(["manifest.json", "composition-evidence.json", "README.txt"]).ToHashSet(StringComparer.Ordinal);
        Require(z.Entries.Count == allowed.Count, "Unexpected ZIP entries.");
        var entries = new Dictionary<string, ZipArchiveEntry>(StringComparer.Ordinal);
        foreach (var e in z.Entries) Require(allowed.Contains(e.FullName) && entries.TryAdd(e.FullName, e), "Unexpected or duplicate ZIP path: " + e.FullName);
        using var doc = JsonDocument.Parse(ReadEntry(entries["manifest.json"], 32768)); var r = doc.RootElement; UniqueJson(r);
        string S(string k) => r.GetProperty(k).GetString() ?? "";
        int N(string k) => r.GetProperty(k).GetInt32();
        bool B(string k) => r.GetProperty(k).GetBoolean();
        Require(N("schema_version") == 1 && S("kind") == "passive-usb-bench" && S("chip") == "esp32" && N("flash_size_bytes") == 4194304 && S("flash_mode") == "dio" && N("flash_frequency_hz") == 40000000 && N("monitor_baud") == 115200, "Unsupported target or manifest.");
        Require(!B("machine_firmware") && !B("hardware_qualified") && B("requires_isolated_usb_module") && !B("automatic_erase"), "Unsupported safety classification.");
        Require(S("verified_source_checkpoint") == "50238071348-1", "Unknown verified source checkpoint.");
        string commit = S("source_commit"), run = S("github_run_id"), attempt = S("github_run_attempt");
        Require(Regex.IsMatch(commit, @"\A[0-9a-f]{40}\z") && Regex.IsMatch(run, @"\A[0-9]{1,20}\z") && Regex.IsMatch(attempt, @"\A[0-9]{1,10}\z"), "Invalid build provenance.");
        Require(expectedTag == null || expectedTag == $"gaggia-wp53-passive-{run}-{attempt}", "Release tag does not match manifest.");
        var parts = r.GetProperty("parts"); Require(parts.GetArrayLength() == Approved.Length, "Wrong image count.");
        var result = new List<FlashPart>();
        foreach (var a in Approved)
        {
            var matches = parts.EnumerateArray().Where(p => p.GetProperty("path").GetString() == a.Name).ToArray(); Require(matches.Length == 1, "Missing or duplicate image: " + a.Name);
            var p = matches[0]; Require(p.GetProperty("offset").GetInt32() == a.Offset && p.GetProperty("bytes").GetInt32() == a.Size && p.GetProperty("sha256").GetString() == a.Hash, "Unapproved image metadata: " + a.Name);
            var bytes = ReadEntry(entries[a.Name], a.Size); Require(bytes.Length == a.Size && Sha(bytes) == a.Hash, "Unapproved image contents: " + a.Name);
            result.Add(new(a.Name, a.Offset, bytes, a.Hash));
        }
        // Validate metadata matches the actual pinned partition-table bytes.
        var table = result[1].Data; var partitions = r.GetProperty("partitions"); int index = 0;
        foreach (var p in partitions.EnumerateArray())
        {
            Require(index < table.Length - 32, "Partition table too long."); var row = table.AsSpan(index, 32);
            Require(row[0] == 0xaa && row[1] == 0x50, "Invalid partition entry.");
            string name = System.Text.Encoding.ASCII.GetString(row.Slice(12,16)).TrimEnd('\0');
            uint U(int i) => System.Buffers.Binary.BinaryPrimitives.ReadUInt32LittleEndian(table.AsSpan(index+i,4));
            Require(p.GetProperty("name").GetString() == name && p.GetProperty("type").GetInt32() == row[2] && p.GetProperty("subtype").GetInt32() == row[3] && p.GetProperty("offset").GetUInt32() == U(4) && p.GetProperty("size").GetUInt32() == U(8) && p.GetProperty("flags").GetUInt32() == U(28), "Partition manifest mismatch.");
            index += 32;
        }
        Require(index == 6*32 && table[index] == 0xeb && table[index+1] == 0xeb, "Unexpected partition count or checksum marker.");
        using var evidence = JsonDocument.Parse(ReadEntry(entries["composition-evidence.json"], 32768)); var evi = evidence.RootElement; UniqueJson(evi);
        Require(evi.GetProperty("project_machine_sources").GetInt32() == 0 && evi.GetProperty("machine_symbols").GetInt32() == 0 && evi.GetProperty("forced_anchors").GetInt32() == 0 && !evi.GetProperty("hardware_qualification").GetBoolean() && evi.GetProperty("binary_bytes").GetInt32() == Approved[3].Size && evi.GetProperty("binary_sha256").GetString() == Approved[3].Hash, "Composition mismatch.");
        var units=evi.GetProperty("translation_units"); Require(units.GetArrayLength()==1 && units[0].GetString()=="src/main.cpp", "Unexpected source composition.");
        _ = ReadEntry(entries["README.txt"], 8192);
        return new(commit, run + "-" + attempt, result.ToArray());
    }
    internal void Stage(string dir)
    {
        Directory.CreateDirectory(dir);
        foreach (var p in Parts) { Require(Sha(p.Data) == p.Hash, "In-memory image changed."); var path=Path.Combine(dir,p.Name); using var f=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.None); f.Write(p.Data); }
    }
}
