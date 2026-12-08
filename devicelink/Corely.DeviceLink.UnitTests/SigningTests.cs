using System.Text;
using Corely.DeviceLink.Requests;
using Corely.DeviceLink.Signing;
using Corely.Security.KeyStore;

namespace Corely.DeviceLink.UnitTests;

public class SigningTests
{
    [Fact]
    public void AddEd25519_PlugsTheProviderIntoCorelySecurity_OnceOnly()
    {
        var factory = Conformance.Factory().AddEd25519();

        Assert.IsType<Ed25519SignatureProvider>(factory.Ed25519());
        Assert.Single(
            factory.ListProviders(),
            p => p.ProviderCode == Ed25519SignatureProvider.CODE
        );
    }

    [Fact]
    public void SignAndVerify_GoThroughCorelySecuritysKeyStores()
    {
        var provider = Conformance.Factory().Ed25519();
        var (publicKey, privateKey) = provider.GetAsymmetricKeyProvider().CreateKeys();
        var store = new InMemoryAsymmetricKeyStoreProvider(publicKey, privateKey);

        var signature = provider.Sign("hello", store);

        Assert.True(provider.Verify("hello", signature, store));
        Assert.False(provider.Verify("hellO", signature, store));
        Assert.True(provider.SignWith("hello", privateKey) == signature);
        Assert.True(provider.Verifies("hello", signature, publicKey));
        Assert.False(provider.Verifies("hello", null, publicKey));
    }

    [Fact]
    public void IsKeyValid_ChecksLengthCurveAndPair()
    {
        var keys = new Ed25519KeyProvider();
        var (publicKey, privateKey) = keys.CreateKeys();

        Assert.True(keys.IsKeyValid(publicKey, privateKey));
        Assert.True(keys.IsKeyValid(publicKey, []));
        Assert.False(keys.IsKeyValid(publicKey, new byte[32]));
        Assert.False(keys.IsKeyValid(publicKey, new byte[31]));
        Assert.False(keys.IsKeyValid(new byte[31], []));
        Assert.Equal(publicKey, Ed25519KeyProvider.PublicKeyOf(privateKey));
    }

    [Fact]
    public void GetSigningCredentials_IsRefused_ForEd25519()
    {
        var provider = new Ed25519SignatureProvider();

        Assert.Throws<NotSupportedException>(() => provider.GetSigningCredentials([], false));
        Assert.Contains("Ed25519", provider.ProviderDescription);
    }

    [Fact]
    public void Verify_RefusesBadBase64_AndTheWrongLength()
    {
        var provider = Conformance.Factory().Ed25519();
        var (publicKey, _) = provider.GetAsymmetricKeyProvider().CreateKeys();

        Assert.False(provider.Verifies("x", "not base64!", publicKey));
        Assert.False(provider.Verifies("x", Convert.ToBase64String(new byte[10]), publicKey));
        Assert.False(provider.Verifies("x", Convert.ToBase64String(new byte[64]), new byte[32]));
    }

    [Fact]
    public void DeviceKeys_VerifyEveryConformanceRequest()
    {
        var keys = new DeviceKeys(Conformance.Factory());
        foreach (var request in Conformance.Cases.GetProperty("signed_requests").EnumerateArray())
        {
            var message = SignedMessage.Build(
                request.GetProperty("method").GetString()!,
                request.GetProperty("path").GetString()!,
                request.GetProperty("time").GetInt64(),
                Conformance.Text(request.GetProperty("settings_id")),
                Conformance.Text(request.GetProperty("firmware")),
                Encoding.UTF8.GetBytes(request.GetProperty("body").GetString()!)
            );

            Assert.Equal(
                request.GetProperty("message").GetString(),
                Encoding.UTF8.GetString(message)
            );
            Assert.True(
                keys.Verifies(
                    request.GetProperty("public_key").GetString()!,
                    message,
                    request.GetProperty("signature").GetString()
                )
            );
        }
    }

    [Fact]
    public void SignWith_MakesTheConformanceSignature_FromTheSeed()
    {
        var request = Conformance.Cases.GetProperty("signed_requests")[0];
        var provider = Conformance.Factory().Ed25519();

        var signature = provider.SignWith(
            request.GetProperty("message").GetString()!,
            Convert.FromBase64String(request.GetProperty("seed").GetString()!)
        );

        Assert.Equal(request.GetProperty("signature").GetString(), signature);
    }

    [Fact]
    public void DeviceKeys_RefuseAChangedMessage_AnotherKey_AndBadUtf8()
    {
        var keys = new DeviceKeys(Conformance.Factory());
        var request = Conformance.Cases.GetProperty("signed_requests")[0];
        var message = Encoding.UTF8.GetBytes(request.GetProperty("message").GetString()!);
        var signature = request.GetProperty("signature").GetString();
        var other = Convert.ToBase64String(new Ed25519KeyProvider().CreateKeys().PublicKey);

        Assert.False(
            keys.Verifies(
                request.GetProperty("public_key").GetString()!,
                [.. message, 32],
                signature
            )
        );
        Assert.False(keys.Verifies(other, message, signature));
        Assert.False(
            keys.Verifies(request.GetProperty("public_key").GetString()!, [0xff, 0xfe], signature)
        );
        Assert.False(keys.Verifies("nope", message, signature));
    }

    [Fact]
    public void Normalize_KeepsAValidKey_AndRefusesTheRest()
    {
        var keys = new DeviceKeys(Conformance.Factory());
        var key = Conformance
            .Cases.GetProperty("signed_requests")[0]
            .GetProperty("public_key")
            .GetString();

        Assert.Equal(key, keys.Normalize(" " + key + " "));
        Assert.Null(keys.Normalize(null));
        Assert.Null(keys.Normalize("   "));
        Assert.Null(keys.Normalize("not base64"));
        Assert.Null(keys.Normalize(Convert.ToBase64String(new byte[31])));
    }

    [Fact]
    public void Decode_And_Text_AreStrict()
    {
        Assert.Null(DeviceKeys.Decode(Convert.ToBase64String(new byte[33])));
        Assert.Equal(32, DeviceKeys.Decode(Convert.ToBase64String(new byte[32]))!.Length);
        Assert.Equal("é", DeviceKeys.Text([0xc3, 0xa9]));
        Assert.Null(DeviceKeys.Text([0xc3]));
    }
}
