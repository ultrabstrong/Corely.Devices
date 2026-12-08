using Corely.DeviceLink.Nearby;
using Corely.DeviceLink.Requests;
using Corely.DeviceLink.Signing;

namespace Corely.DeviceLink.UnitTests;

public class NearbyPassTests
{
    private static readonly System.Text.Json.JsonElement Case = Conformance.Cases.GetProperty(
        "nearby_pass"
    );

    private static string Text(string name) => Case.GetProperty(name).GetString()!;

    private static long Number(string name) => Case.GetProperty(name).GetInt64();

    [Fact]
    public void Message_MatchesTheConformanceCase()
    {
        Assert.Equal(
            Text("message"),
            NearbyPass.Message(Text("mac").ToUpperInvariant(), Text("challenge"), Number("expires"))
        );
        Assert.Equal(NearbyPass.LONGEST_SECONDS, Number("longest_s"));
    }

    [Fact]
    public void Sign_GivesTheConformanceSignature_ForTheConformanceKey()
    {
        var ed25519 = Conformance.Factory().Ed25519();
        var seed = Convert.FromBase64String(Text("seed"));
        var now = DateTimeOffset.FromUnixTimeSeconds(Number("now"));
        var lifetime = TimeSpan.FromSeconds(Number("expires") - Number("now"));

        var pass = NearbyPass.Sign(ed25519, seed, Text("mac"), Text("challenge"), now, lifetime);

        Assert.Equal(Text("signature"), pass.Signature);
        Assert.Equal(Number("expires"), pass.Expires);
        Assert.Equal(
            Text("public_key"),
            Convert.ToBase64String(Ed25519KeyProvider.PublicKeyOf(seed))
        );
        Assert.True(
            ed25519.Verifies(
                Text("message"),
                pass.Signature,
                Convert.FromBase64String(Text("public_key"))
            )
        );
    }

    [Theory]
    [InlineData("28cdc1a700a", "00112233445566778899aabbccddeeff", 300)]
    [InlineData("28cdc1a700a7", "00112233445566778899AABBCCDDEEFF", 300)]
    [InlineData("28cdc1a700a7", "0011", 300)]
    [InlineData("28cdc1a700a7", "00112233445566778899aabbccddeeff", 601)]
    [InlineData("28cdc1a700a7", "00112233445566778899aabbccddeeff", 0)]
    public void Sign_RefusesABadMacChallengeOrLifetime(string mac, string challenge, int seconds)
    {
        var ed25519 = Conformance.Factory().Ed25519();
        var seed = Convert.FromBase64String(Text("seed"));

        Assert.ThrowsAny<ArgumentException>(() =>
            NearbyPass.Sign(
                ed25519,
                seed,
                mac,
                challenge,
                DateTimeOffset.UnixEpoch,
                TimeSpan.FromSeconds(seconds)
            )
        );
    }

    [Fact]
    public void NearbyKeyHeader_MatchesTheConformanceCase()
    {
        var prefix = Conformance.Cases.GetProperty("prefix").GetString()!;

        Assert.Equal(
            Conformance.Cases.GetProperty("nearby_key_header").GetString(),
            new DeviceLinkHeaders(prefix).NearbyKey
        );
    }
}
