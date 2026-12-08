using System.Globalization;
using System.Text;

namespace Corely.DeviceLink.Requests;

public static class SignedMessage
{
    public static byte[] Build(
        string method,
        string pathAndQuery,
        long time,
        string? settingsId,
        string? firmware,
        ReadOnlySpan<byte> body
    ) =>
        [
            .. Encoding.UTF8.GetBytes(
                string.Create(
                    CultureInfo.InvariantCulture,
                    $"{method}\n{pathAndQuery}\n{time}\n{settingsId}\n{firmware}\n"
                )
            ),
            .. body,
        ];
}
