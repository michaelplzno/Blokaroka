using System.Buffers.Binary;
using System.IO.Compression;

namespace TaskbarExpress;

// The branded background is prepared once by packaging/Brand.cjs.
// Only the numeric geometry of an approved car is painted at request time.
internal static class ShareCard
{
    private const int Width = 1200, Height = 630;
    private static readonly byte[] Background = ReadBackground();

    private static byte[] ReadBackground()
    {
        using var file = typeof(ShareCard).Assembly.GetManifestResourceStream("ShareCard")!;
        using var data = new GZipStream(file, CompressionMode.Decompress);
        var pixels = new byte[Width * Height * 3];
        data.ReadExactly(pixels);
        return pixels;
    }

    public static byte[] Draw(int[][] pieces)
    {
        var pixels = (byte[])Background.Clone();
        // Fit the same 16 by 12 grid on the right-hand flatcar.
        int columns = pieces.Max(p => p[0] + p[2]);
        int rows = pieces.Max(p => p[1] + 1);
        int pitch = Math.Min(75, Math.Min(478 / columns, 375 / rows));
        void Paint(int x, int y, int w, int h, byte[] color, int shade = 0)
        {
            for (int row = y; row < y + h; row++)
            for (int col = x; col < x + w; col++)
            for (int c = 0; c < 3; c++)
                pixels[(row * Width + col) * 3 + c] = (byte)Math.Clamp(color[c] + shade, 0, 255);
        }
        var occupied = new bool[12, 16];
        foreach (var piece in pieces)
        {
            int x = piece[0], y = piece[1], size = piece[2];
            int left = 915 - columns * pitch / 2 + x * pitch;
            int top = 458 - (rows - y) * pitch;
            byte[] color = Convert.FromHexString(Review.Palette[piece[3]]);
            for (int i = 0; i < size; i++)
            {
                if (y == 0 || !occupied[y - 1, x + i])
                    Paint(left + i * pitch + pitch / 5, top - pitch / 5, pitch * 3 / 5, pitch / 5, color);
                occupied[y, x + i] = true;
            }
            Paint(left, top, size * pitch, pitch, color);
            Paint(left, top, size * pitch, pitch / 7, color, 30);
            Paint(left, top + pitch - pitch / 6, size * pitch, pitch / 6, color, -29);
            Paint(left, top, 1, pitch, color, -45);
        }
        return Encode(pixels);
    }

    // A fixed 8-bit RGB PNG only needs these three chunks. ZLibStream
    // accepts a zero filter byte followed by the RGB data for each row.
    private static byte[] Encode(byte[] pixels)
    {
        using var png = new MemoryStream();
        png.Write([137, 80, 78, 71, 13, 10, 26, 10]);
        byte[] header = new byte[13];
        BinaryPrimitives.WriteInt32BigEndian(header, Width);
        BinaryPrimitives.WriteInt32BigEndian(header.AsSpan(4), Height);
        header[8] = 8;
        header[9] = 2;
        Chunk(png, "IHDR"u8, header);
        using var data = new MemoryStream();
        using (var zip = new ZLibStream(data, CompressionLevel.Fastest, leaveOpen: true))
        {
            for (int row = 0; row < Height; row++)
            {
                zip.WriteByte(0);
                zip.Write(pixels, row * Width * 3, Width * 3);
            }
        }
        Chunk(png, "IDAT"u8, data.ToArray());
        Chunk(png, "IEND"u8, []);
        return png.ToArray();
    }

    private static void Chunk(Stream output, ReadOnlySpan<byte> name, ReadOnlySpan<byte> data)
    {
        Span<byte> field = stackalloc byte[4];
        BinaryPrimitives.WriteInt32BigEndian(field, data.Length);
        output.Write(field);
        uint crc = uint.MaxValue;
        void Write(ReadOnlySpan<byte> bytes)
        {
            output.Write(bytes);
            foreach (byte b in bytes)
            {
                crc ^= b;
                for (int i = 0; i < 8; i++)
                    crc = (crc >> 1) ^ ((crc & 1) == 0 ? 0 : 0xedb88320u);
            }
        }
        Write(name);
        Write(data);
        BinaryPrimitives.WriteUInt32BigEndian(field, ~crc);
        output.Write(field);
    }
}
