using System.Text;
using Corely.Security.Signature.Factories;

namespace Corely.DeviceLink.Signing;

public sealed class DeviceKeys(IAsymmetricSignatureProviderFactory signatures) : IDeviceKeys
{
    public const string ALGORITHM = "ed25519";

    private static readonly UTF8Encoding StrictUtf8 = new(false, true);

    public string? Normalize(string? publicKey) =>
        Decode(publicKey) is { } key
        && signatures.Ed25519().GetAsymmetricKeyProvider().IsKeyValid(key, [])
            ? Convert.ToBase64String(key)
            : null;

    public bool Verifies(string publicKey, byte[] message, string? signature) =>
        Decode(publicKey) is { } key
        && Text(message) is { } text
        && signatures.Ed25519().Verifies(text, signature, key);

    public static byte[]? Decode(string? publicKey)
    {
        if (string.IsNullOrWhiteSpace(publicKey))
            return null;
        try
        {
            var key = Convert.FromBase64String(publicKey.Trim());
            return key.Length == Ed25519KeyProvider.PUBLIC_KEY_BYTES ? key : null;
        }
        catch (FormatException)
        {
            return null;
        }
    }

    public static string? Text(byte[] message)
    {
        try
        {
            return StrictUtf8.GetString(message);
        }
        catch (DecoderFallbackException)
        {
            return null;
        }
    }
}
