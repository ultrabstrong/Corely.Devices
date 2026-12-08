using System.Security.Cryptography;
using Corely.Security.Keys;
using Org.BouncyCastle.Math.EC.Rfc8032;

namespace Corely.DeviceLink.Signing;

public sealed class Ed25519KeyProvider : IAsymmetricKeyProvider
{
    public const int PUBLIC_KEY_BYTES = 32;
    public const int PRIVATE_KEY_BYTES = 32;

    public (byte[] PublicKey, byte[] PrivateKey) CreateKeys()
    {
        var privateKey = RandomNumberGenerator.GetBytes(PRIVATE_KEY_BYTES);
        return (PublicKeyOf(privateKey), privateKey);
    }

    public bool IsKeyValid(ReadOnlySpan<byte> publicKey, ReadOnlySpan<byte> privateKey)
    {
        if (publicKey.Length != PUBLIC_KEY_BYTES)
            return false;
        var key = publicKey.ToArray();
        if (!Ed25519.ValidatePublicKeyFull(key, 0))
            return false;
        if (privateKey.IsEmpty)
            return true;
        return privateKey.Length == PRIVATE_KEY_BYTES
            && PublicKeyOf(privateKey).AsSpan().SequenceEqual(key);
    }

    public static byte[] PublicKeyOf(ReadOnlySpan<byte> privateKey)
    {
        var seed = privateKey.ToArray();
        try
        {
            var publicKey = new byte[PUBLIC_KEY_BYTES];
            Ed25519.GeneratePublicKey(seed, 0, publicKey, 0);
            return publicKey;
        }
        finally
        {
            CryptographicOperations.ZeroMemory(seed);
        }
    }
}
