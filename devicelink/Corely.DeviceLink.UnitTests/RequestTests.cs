using System.Text;
using Corely.DeviceLink.Requests;

namespace Corely.DeviceLink.UnitTests;

public class RequestTests
{
    [Fact]
    public void DeviceLinkHeaders_NameEveryHeader_FromThePrefix()
    {
        var headers = new DeviceLinkHeaders(Conformance.Cases.GetProperty("prefix").GetString()!);

        Assert.Equal(
            Conformance
                .Cases.GetProperty("request_headers")
                .EnumerateArray()
                .Select(e => e.GetString()),
            headers.RequestNames
        );
        Assert.Equal(
            Conformance
                .Cases.GetProperty("answer_headers")
                .EnumerateArray()
                .Select(e => e.GetString()),
            headers.AnswerNames
        );
    }

    [Fact]
    public void From_ReadsEveryHeader_ThroughTheGivenLookup()
    {
        var headers = new DeviceLinkHeaders("X-A");
        var given = new Dictionary<string, string>
        {
            ["X-A-Time"] = "5",
            ["X-A-Signature"] = "S",
            ["X-A-Settings-Id"] = "I",
            ["X-A-Firmware"] = "F",
        };

        var request = SignedRequest.From("GET", "/p", [], headers, n => given.GetValueOrDefault(n));

        Assert.Equal(new SignedRequest("GET", "/p", "5", "S", "I", "F", []).Time, request.Time);
        Assert.Equal(("S", "I", "F"), (request.Signature, request.SettingsId, request.Firmware));
    }

    [Fact]
    public void SentAt_TakesATimeInsideTheWindow_AndRefusesTheRest()
    {
        var window = Conformance.Cases.GetProperty("signed_window_s").GetInt32();
        var now = DateTimeOffset.FromUnixTimeSeconds(1_765_000_000);
        SignedRequest At(string? time) => new("GET", "/p", time, null, null, null, []);

        Assert.Equal(window, (int)SignedRequest.Window.TotalSeconds);
        Assert.Equal(1_765_000_000 - window, At($"{1_765_000_000 - window}").SentAt(now));
        Assert.Equal(1_765_000_000 + window, At($"{1_765_000_000 + window}").SentAt(now));
        Assert.Null(At($"{1_765_000_000 - window - 1}").SentAt(now));
        Assert.Null(At("soon").SentAt(now));
        Assert.Null(At(null).SentAt(now));
    }

    [Fact]
    public void Message_IsTheConformanceMessage_ForTheTimeItWasSent()
    {
        foreach (var c in Conformance.Cases.GetProperty("signed_requests").EnumerateArray())
        {
            var request = new SignedRequest(
                c.GetProperty("method").GetString()!,
                c.GetProperty("path").GetString()!,
                $"{c.GetProperty("time").GetInt64()}",
                c.GetProperty("signature").GetString(),
                Conformance.Text(c.GetProperty("settings_id")),
                Conformance.Text(c.GetProperty("firmware")),
                Encoding.UTF8.GetBytes(c.GetProperty("body").GetString()!)
            );

            Assert.Equal(
                c.GetProperty("message").GetString(),
                Encoding.UTF8.GetString(request.Message(c.GetProperty("time").GetInt64()))
            );
        }
    }

    [Fact]
    public void Build_LeavesAnEmptyLine_ForAMissingVersion()
    {
        Assert.Equal(
            "GET\n/p\n7\n\n\n",
            Encoding.UTF8.GetString(SignedMessage.Build("GET", "/p", 7, null, null, []))
        );
    }
}
