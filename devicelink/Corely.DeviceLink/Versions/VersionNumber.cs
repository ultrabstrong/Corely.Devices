using System.Globalization;

namespace Corely.DeviceLink.Versions;

public readonly record struct VersionNumber(int Major, int Minor, int Patch)
    : IComparable<VersionNumber>
{
    public const int MAX_DIGITS = 9;

    public static readonly VersionNumber Zero = new(0, 0, 0);

    public static VersionNumber Of(string? version)
    {
        if (string.IsNullOrWhiteSpace(version))
            return Zero;
        var parts = version.Split('+', 2)[0].Split('.');
        if (parts.Length != 3)
            return Zero;
        var numbers = new int[3];
        for (var i = 0; i < 3; i++)
        {
            if (
                parts[i].Length == 0
                || parts[i].Length > MAX_DIGITS
                || !parts[i].All(char.IsAsciiDigit)
                || !int.TryParse(
                    parts[i],
                    NumberStyles.None,
                    CultureInfo.InvariantCulture,
                    out numbers[i]
                )
            )
                return Zero;
        }
        return new(numbers[0], numbers[1], numbers[2]);
    }

    public int CompareTo(VersionNumber other) =>
        Major != other.Major ? Major.CompareTo(other.Major)
        : Minor != other.Minor ? Minor.CompareTo(other.Minor)
        : Patch.CompareTo(other.Patch);

    public static bool operator <(VersionNumber a, VersionNumber b) => a.CompareTo(b) < 0;

    public static bool operator >(VersionNumber a, VersionNumber b) => a.CompareTo(b) > 0;

    public static bool operator <=(VersionNumber a, VersionNumber b) => a.CompareTo(b) <= 0;

    public static bool operator >=(VersionNumber a, VersionNumber b) => a.CompareTo(b) >= 0;

    public override string ToString() =>
        string.Create(CultureInfo.InvariantCulture, $"{Major}.{Minor}.{Patch}");
}
