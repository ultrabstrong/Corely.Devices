using Corely.DeviceLink.Versions;

namespace Corely.DeviceLink.Updates;

public static class FirmwareAnnouncement
{
    public static string? For(
        string? started,
        string? running,
        string? latest,
        VersionNumber minimum,
        bool autoUpdate
    )
    {
        if (!string.IsNullOrWhiteSpace(started))
            return started;
        if (string.IsNullOrWhiteSpace(latest))
            return null;
        var runs = VersionNumber.Of(running);
        if (VersionNumber.Of(latest) <= runs)
            return null;
        return runs < minimum || autoUpdate ? latest : null;
    }
}
