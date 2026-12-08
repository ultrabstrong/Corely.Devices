using System.Security.Cryptography;
using System.Text;
using Corely.Security.Keys;
using Corely.Security.Signature.Providers;
using Microsoft.IdentityModel.Tokens;
using Org.BouncyCastle.Math.EC.Rfc8032;

namespace Corely.DeviceLink.Signing;

public sealed class Ed25519SignatureProvider() : AsymmetricSignatureProviderBase(CODE)
{
    public const string CODE = "Ed25519-SHA256";
    public const int SIGNATURE_BYTES = 64;

    public override string ProviderDescription =>
        "Ed25519 over the SHA-256 of the UTF-8 data, as devices on the Corely device link sign. "
        + "Keys are the raw 32 byte public key and 32 byte seed; signatures are the raw 64 bytes, Base64-encoded.";

    private readonly Ed25519KeyProvider _keyProvider = new();

    public override IAsymmetricKeyProvider GetAsymmetricKeyProvider() => _keyProvider;

    public override SigningCredentials GetSigningCredentials(
        ReadOnlySpan<byte> key,
        bool isKeyPrivate
    ) =>
        throw new NotSupportedException(
            "Ed25519 has no signing credentials in Microsoft.IdentityModel"
        );

    protected override string SignInternal(string value, ReadOnlySpan<byte> privateKey)
    {
        var digest = SHA256.HashData(Encoding.UTF8.GetBytes(value));
        var seed = privateKey.ToArray();
        try
        {
            var signature = new byte[SIGNATURE_BYTES];
            Ed25519.Sign(seed, 0, digest, 0, digest.Length, signature, 0);
            return Convert.ToBase64String(signature);
        }
        finally
        {
            CryptographicOperations.ZeroMemory(seed);
        }
    }

    protected override bool VerifyInternal(
        string value,
        string signature,
        ReadOnlySpan<byte> publicKey
    )
    {
        if (!_keyProvider.IsKeyValid(publicKey, []))
            return false;
        byte[] given;
        try
        {
            given = Convert.FromBase64String(signature.Trim());
        }
        catch (FormatException)
        {
            return false;
        }
        if (given.Length != SIGNATURE_BYTES)
            return false;
        var digest = SHA256.HashData(Encoding.UTF8.GetBytes(value));
        return Ed25519.Verify(given, 0, publicKey.ToArray(), 0, digest, 0, digest.Length);
    }
}
