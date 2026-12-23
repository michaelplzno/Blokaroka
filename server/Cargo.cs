using System.Text.Json;

namespace TaskbarExpress;

// Accept only the portable format. Never republish an input JSON document.
public sealed class Cargo
{
    public int Version => 1;
    public int[][] Pieces { get; }
    private Cargo(int[][] pieces) => Pieces = pieces;

    public static Cargo Parse(byte[] data)
    {
        if (data.Length > 8192)
            throw new InvalidDataException("Train car exceeds 8 KiB.");
        using var doc = JsonDocument.Parse(data, new JsonDocumentOptions { MaxDepth = 3 });
        var root = doc.RootElement;
        if (root.ValueKind != JsonValueKind.Object || root.EnumerateObject().Count() != 2 ||
            !root.TryGetProperty("version", out var version) || version.ValueKind != JsonValueKind.Number ||
            !version.TryGetInt32(out int v) || v != 1 ||
            !root.TryGetProperty("pieces", out var array) || array.ValueKind != JsonValueKind.Array ||
            array.GetArrayLength() is < 1 or > 192)
            throw new InvalidDataException("Expected a version 1 car with 1 to 192 pieces.");

        var pieces = array.Deserialize<int[][]>()!;
        ValidateGrid(pieces);
        return new Cargo(pieces);
    }

    private static void ValidateGrid(int[][] pieces)
    {
        // Reading from top to bottom means that every upper neighbor
        // already has an owner by the time we inspect a snap.
        // owner[y,x] is one-based. An occupied cell alone does not imply a snap.
        int[,] owner = new int[12, 16];
        var links = pieces.Select(_ => new List<int>()).ToArray();
        int last = -1;
        bool touchesLeft = false;
        for (int i = 0; i < pieces.Length; i++)
        {
            if (pieces[i] is not [int x, int y, int width, int color, int above] ||
                width is not (1 or 2 or 4) || x < 0 || x > 16 - width || y is < 0 or >= 12 ||
                color is < 0 or > 16 || above < 0 || above >= (1 << width) || y * 16 + x <= last)
                throw new InvalidDataException($"Invalid piece or order at index {i}.");
            last = y * 16 + x;
            touchesLeft |= x == 0;
            for (int dx = 0; dx < width; dx++)
            {
                int col = x + dx;
                if (owner[y, col] != 0)
                    throw new InvalidDataException("Overlapping pieces.");
                owner[y, col] = i + 1;
                // The leftmost blok is bit zero. Side contact and unsnapped
                // bloks must never join two otherwise separate builds.
                if ((above & (1 << dx)) == 0)
                    continue;
                if (y == 0 || owner[y - 1, col] == 0)
                    throw new InvalidDataException("Missing piece above a snap.");
                int other = owner[y - 1, col] - 1;
                links[i].Add(other);
                links[other].Add(i);
            }
        }

        if (!touchesLeft || pieces[0][1] != 0)
            throw new InvalidDataException("Offset the build to its top and left edges.");
        CheckConnected(links);
    }

    // A bridge may join two towers at any height, so follow the actual
    // links in both directions before deciding if any piece is isolated.
    private static void CheckConnected(List<int>[] links)
    {
        var seen = new HashSet<int>();
        var pending = new Stack<int>();
        pending.Push(0);
        while (pending.TryPop(out int i))
            if (seen.Add(i))
                foreach (int other in links[i])
                    pending.Push(other);
        if (seen.Count != links.Length)
            throw new InvalidDataException("Disconnected pieces.");
    }
}
