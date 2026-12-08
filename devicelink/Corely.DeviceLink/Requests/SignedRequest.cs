using System.Globalization;

namespace Corely.DeviceLink.Requests;

public sealed record SignedRequest(
    string Method,
    string PathAndQuery,
    string? Time,
    string? Signature,
    string? SettingsId,
    string? Firmware,
    byte[] Body
)
{
    public static readonly TimeSpan Window = TimeSpan.FromMinutes(5);

    public static SignedRequest From(
        string method,
        string pathAndQuery,
        byte[] body,
        DeviceLinkHeaders headers,
        Func<string, string?> header
    ) =>
        new(
            method,
            pathAndQuery,
            header(headers.Time),
            header(headers.Signature),
            header(headers.SettingsId),
            header(headers.Firmware),
            body
        );

    public long? SentAt(DateTimeOffset now) =>
        long.TryParse(
            Time,
            NumberStyles.AllowLeadingSign,
            CultureInfo.InvariantCulture,
            out var sent
        )
        && Math.Abs(now.ToUnixTimeSeconds() - sent) <= Window.TotalSeconds
            ? sent
            : null;

    public byte[] Message(long sentAt) =>
        SignedMessage.Build(Method, PathAndQuery, sentAt, SettingsId, Firmware, Body);
}
