using System.Text.Json;
using Corely.DeviceLink.Updates;
using Corely.DeviceLink.Versions;

namespace Corely.DeviceLink.UnitTests;

public class VersionTests
{
    private static JsonElement Versions => Conformance.Cases.GetProperty("versions");

    [Fact]
    public void Of_ReadsEveryConformanceNumber()
    {
        foreach (var c in Versions.GetProperty("numbers").EnumerateArray())
        {
            var expected = c[1].EnumerateArray().Select(e => e.GetInt32()).ToArray();
            Assert.Equal(
                new VersionNumber(expected[0], expected[1], expected[2]),
                VersionNumber.Of(Conformance.Text(c[0]))
            );
        }
    }

    [Fact]
    public void CompareTo_OrdersEveryConformancePair()
    {
        foreach (var c in Versions.GetProperty("comparisons").EnumerateArray())
        {
            var a = VersionNumber.Of(Conformance.Text(c[0]));
            var b = VersionNumber.Of(Conformance.Text(c[1]));
            Assert.Equal(c[2].GetInt32(), Math.Sign(a.CompareTo(b)));
        }
    }

    [Fact]
    public void Operators_AgreeWithCompareTo()
    {
        var low = VersionNumber.Of("1.2.3");
        var high = VersionNumber.Of("1.10.0");

        Assert.True(low < high);
        Assert.True(high > low);
        Assert.True(low <= VersionNumber.Of("1.2.3+b"));
        Assert.True(high >= VersionNumber.Of("1.10.0+b"));
        Assert.Equal("1.10.0", high.ToString());
        Assert.Equal(VersionNumber.Zero, VersionNumber.Of("x"));
    }

    [Fact]
    public void VersionsAnswer_HasEveryConformanceField_AndTheFrozenPath()
    {
        var minimums = new MinimumVersions(
            new VersionNumber(0, 1, 0),
            new VersionNumber(0, 2, 0),
            new VersionNumber(0, 3, 0)
        );

        var json = JsonSerializer.SerializeToElement(VersionsAnswer.From(minimums, "0.4.0+x"));

        Assert.Equal(
            VersionsAnswer.PATH,
            Versions.GetProperty("endpoint").GetProperty("path").GetString()
        );
        foreach (
            var field in Versions.GetProperty("endpoint").GetProperty("fields").EnumerateArray()
        )
            Assert.True(json.TryGetProperty(field.GetString()!, out _), field.GetString());
        Assert.Equal("0.2.0", json.GetProperty("minimum_app").GetString());
        Assert.Equal("0.4.0+x", json.GetProperty("latest_firmware").GetString());
    }

    [Fact]
    public void For_AnnouncesEveryConformanceCase()
    {
        foreach (var c in Conformance.Cases.GetProperty("announcements").EnumerateArray())
        {
            Assert.Equal(
                Conformance.Text(c.GetProperty("announced")),
                FirmwareAnnouncement.For(
                    Conformance.Text(c.GetProperty("started")),
                    Conformance.Text(c.GetProperty("running")),
                    Conformance.Text(c.GetProperty("latest")),
                    VersionNumber.Of(c.GetProperty("minimum").GetString()),
                    c.GetProperty("auto_update").GetBoolean()
                )
            );
        }
    }

    [Fact]
    public void Latest_ReadsASignedManifest_AndIgnoresAnythingElse()
    {
        var folder = Directory.CreateTempSubdirectory("devicelink-firmware-");
        try
        {
            var releases = new FirmwareFolder(folder.FullName);
            var manifest = Path.Combine(folder.FullName, FirmwareFolder.MANIFEST);

            Assert.Null(releases.Latest());
            File.WriteAllText(manifest, """{"version":"1.0.0","files":[]}""");
            Assert.Null(releases.Latest());
            File.WriteAllText(manifest, "not json");
            Assert.Null(releases.Latest());
            File.WriteAllText(manifest, """{"version":"","files":[],"signature":"00"}""");
            Assert.Null(releases.Latest());
            File.WriteAllText(manifest, """{"version":"1.0.0","files":[],"signature":"00"}""");
            Assert.Equal(new FirmwareRelease("1.0.0"), releases.Latest());
            Assert.Equal(
                $"{FirmwareFolder.PATH}/{FirmwareFolder.MANIFEST}",
                Conformance.Cases.GetProperty("release").GetProperty("manifest_path").GetString()
            );
        }
        finally
        {
            folder.Delete(recursive: true);
        }
    }
}
