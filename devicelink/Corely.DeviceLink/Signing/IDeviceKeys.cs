namespace Corely.DeviceLink.Signing;

public interface IDeviceKeys
{
    string? Normalize(string? publicKey);

    bool Verifies(string publicKey, byte[] message, string? signature);
}
