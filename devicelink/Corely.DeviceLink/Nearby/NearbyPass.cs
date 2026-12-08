using System.Globalization;
using System.Text.Json.Serialization;
using Corely.DeviceLink.Signing;
using Corely.Security.Signature.Providers;

namespace Corely.DeviceLink.Nearby;

public sealed record NearbyPass(
    [property: JsonPropertyName("mac")] string Mac,
    [property: JsonPropertyName("challenge")] string Challenge,
    [property: JsonPropertyName("expires")] long Expires,
    [property: JsonPropertyName("signature")] string Signature
)
{
    public const int LONGEST_SECONDS = 600;
    public const int CHALLENGE_HEX_LENGTH = 32;
    public const int MAC_HEX_LENGTH = 12;

    public static string Message(string mac, string challenge, long expires) =>
        string.Create(
            CultureInfo.InvariantCulture,
            $"nearby\n{mac.ToLowerInvariant()}\n{challenge}\n{expires}"
        );

    public static bool IsChallenge(string? challenge) =>
        challenge is { Length: CHALLENGE_HEX_LENGTH } && challenge.All(IsLowerHex);

    public static bool IsMac(string? mac) =>
        mac is { Length: MAC_HEX_LENGTH } && mac.ToLowerInvariant().All(IsLowerHex);

    public static NearbyPass Sign(
        IAsymmetricSignatureProvider ed25519,
        byte[] privateKey,
        string mac,
        string challenge,
        DateTimeOffset now,
        TimeSpan lifetime
    )
    {
        if (!IsMac(mac))
            throw new ArgumentException("mac must be 12 hex digits", nameof(mac));
        if (!IsChallenge(challenge))
            throw new ArgumentException(
                "challenge must be 32 lowercase hex digits",
                nameof(challenge)
            );
        if (lifetime <= TimeSpan.Zero || lifetime > TimeSpan.FromSeconds(LONGEST_SECONDS))
            throw new ArgumentOutOfRangeException(
                nameof(lifetime),
                $"a pass lasts more than nothing and at most {LONGEST_SECONDS} seconds"
            );
        var lowerMac = mac.ToLowerInvariant();
        var expires = now.ToUnixTimeSeconds() + (long)lifetime.TotalSeconds;
        var signature = ed25519.SignWith(Message(lowerMac, challenge, expires), privateKey);
        return new NearbyPass(lowerMac, challenge, expires, signature);
    }

    private static bool IsLowerHex(char c) => c is >= '0' and <= '9' or >= 'a' and <= 'f';
}
