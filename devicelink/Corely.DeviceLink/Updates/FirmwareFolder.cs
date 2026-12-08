using System.Text.Json;

namespace Corely.DeviceLink.Updates;

public sealed class FirmwareFolder(string folder) : IFirmwareReleases
{
    public const string MANIFEST = "manifest.json";
    public const string PATH = "/firmware";

    public string Folder { get; } = folder;

    public FirmwareRelease? Latest()
    {
        try
        {
            using var stream = File.OpenRead(Path.Combine(Folder, MANIFEST));
            using var doc = JsonDocument.Parse(stream);
            return
                doc.RootElement.TryGetProperty("version", out var version)
                && version.ValueKind == JsonValueKind.String
                && !string.IsNullOrWhiteSpace(version.GetString())
                && doc.RootElement.TryGetProperty("signature", out _)
                ? new FirmwareRelease(version.GetString()!)
                : null;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException)
        {
            return null;
        }
    }
}
