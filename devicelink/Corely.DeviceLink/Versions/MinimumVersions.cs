namespace Corely.DeviceLink.Versions;

public sealed record MinimumVersions(
    VersionNumber Firmware,
    VersionNumber App,
    VersionNumber FirmwareForApp
);
