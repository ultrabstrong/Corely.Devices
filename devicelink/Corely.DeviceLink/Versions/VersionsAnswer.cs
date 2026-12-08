using System.Text.Json.Serialization;

namespace Corely.DeviceLink.Versions;

public sealed record VersionsAnswer(
    [property: JsonPropertyName("minimum_firmware")] string MinimumFirmware,
    [property: JsonPropertyName("minimum_app")] string MinimumApp,
    [property: JsonPropertyName("minimum_firmware_for_app")] string MinimumFirmwareForApp,
    [property: JsonPropertyName("latest_firmware")] string? LatestFirmware
)
{
    public const string PATH = "/api/v1/versions";

    public static VersionsAnswer From(MinimumVersions minimums, string? latestFirmware) =>
        new(
            minimums.Firmware.ToString(),
            minimums.App.ToString(),
            minimums.FirmwareForApp.ToString(),
            latestFirmware
        );
}
