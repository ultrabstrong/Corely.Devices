using Corely.Security.KeyStore;
using Corely.Security.Signature.Factories;
using Corely.Security.Signature.Providers;

namespace Corely.DeviceLink.Signing;

public static class Ed25519SignatureProviderFactoryExtensions
{
    extension(IAsymmetricSignatureProviderFactory factory)
    {
        public IAsymmetricSignatureProviderFactory AddEd25519()
        {
            if (!factory.ListProviders().Any(p => p.ProviderCode == Ed25519SignatureProvider.CODE))
                factory.AddProvider(Ed25519SignatureProvider.CODE, new Ed25519SignatureProvider());
            return factory;
        }

        public IAsymmetricSignatureProvider Ed25519() =>
            factory.GetProvider(Ed25519SignatureProvider.CODE);
    }

    extension(IAsymmetricSignatureProvider provider)
    {
        public bool Verifies(string data, string? signature, byte[] publicKey) =>
            !string.IsNullOrWhiteSpace(signature)
            && provider.Verify(
                data,
                signature,
                new InMemoryAsymmetricKeyStoreProvider(publicKey, [])
            );

        public string SignWith(string data, byte[] privateKey) =>
            provider.Sign(data, new InMemoryAsymmetricKeyStoreProvider([], privateKey));
    }
}
