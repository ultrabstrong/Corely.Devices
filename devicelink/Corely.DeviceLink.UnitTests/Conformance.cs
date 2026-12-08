using System.Text.Json;
using Corely.DeviceLink.Signing;
using Corely.Security.Signature;
using Corely.Security.Signature.Factories;

namespace Corely.DeviceLink.UnitTests;

internal static class Conformance
{
    public static JsonElement Cases { get; } = Load();

    public static IAsymmetricSignatureProviderFactory Factory() =>
        new AsymmetricSignatureProviderFactory(
            AsymmetricSignatureConstants.ECDSA_SHA256_CODE
        ).AddEd25519();

    public static string? Text(JsonElement value) =>
        value.ValueKind == JsonValueKind.Null ? null : value.GetString();

    private static JsonElement Load()
    {
        using var doc = JsonDocument.Parse(
            File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "conformance", "cases.json"))
        );
        return doc.RootElement.Clone();
    }
}
