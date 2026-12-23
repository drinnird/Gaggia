using System.IO.Compression;

namespace Gaggia.Flasher;

// Local Actions ZIP compatibility only. No GitHub authentication or network client.
internal static class ActionsClient
{
    internal const string InnerName="Gaggia-operational-firmware.zip";
    internal static byte[] ExtractInner(byte[] outer)
    {
        FirmwarePackage.Require(outer.Length is >0 and <=FirmwarePackage.MaxInspectionZip,"Invalid Actions archive size.");
        using var z=new ZipArchive(new MemoryStream(outer,false),ZipArchiveMode.Read);
        var entries=z.Entries.Where(e=>e.FullName==InnerName).ToArray();
        FirmwarePackage.Require(entries.Length==1&&entries[0].Length is >0 and <=FirmwarePackage.MaxZip,"Missing, duplicate or oversized operational firmware ZIP in Actions artifact.");
        using var s=entries[0].Open();var inner=FirmwarePackage.BoundedRead(s,FirmwarePackage.MaxZip);
        FirmwarePackage.Require(inner.LongLength==entries[0].Length,"Inner firmware ZIP length mismatch.");return inner;
    }
}
