using System.Text.Json;
using Microsoft.Data.Sqlite;

namespace TaskbarExpress;

public record Car(long Number, DateTimeOffset PublishedAt, JsonElement Cargo);
public record Totals(long Cars, long Bloks, long CarsLast24Hours);

public sealed partial class TrainStore
{
    private readonly string connectionString;

    public TrainStore(string file)
    {
        connectionString = new SqliteConnectionStringBuilder { DataSource = file }.ToString();
        using var db = Open();
        using var command = db.CreateCommand();
        // WAL lets visitors keep reading while a new car is being added.
        // Keep the original column name for existing local databases.
        // This table only receives approved builds. Pending submissions
        // and private receipts have no representation here.
        command.CommandText = """
            PRAGMA journal_mode=WAL;
            CREATE TABLE IF NOT EXISTS cars (
                number INTEGER PRIMARY KEY AUTOINCREMENT,
                published INTEGER NOT NULL,
                cargo TEXT NOT NULL,
                studs INTEGER NOT NULL CHECK(studs BETWEEN 1 AND 192)
            );
            CREATE TABLE IF NOT EXISTS shipments (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                ticket TEXT NOT NULL UNIQUE,
                fingerprint TEXT NOT NULL,
                submitted INTEGER NOT NULL,
                state TEXT NOT NULL CHECK(state IN ('pending','approved','declined','withdrawn','removed','expired')),
                cargo TEXT,
                car INTEGER UNIQUE
            );
            CREATE INDEX IF NOT EXISTS review_queue ON shipments(state, submitted);
            CREATE TABLE IF NOT EXISTS reports (
                car INTEGER NOT NULL,
                reason TEXT NOT NULL,
                reported INTEGER NOT NULL,
                PRIMARY KEY(car, reason)
            );
            """;
        command.ExecuteNonQuery();
    }

    private SqliteConnection Open()
    {
        var db = new SqliteConnection(connectionString);
        db.Open();
        return db;
    }

    public long Publish(Cargo car, DateTimeOffset now)
    {
        using var db = Open();
        return Publish(db, null, car, now);
    }

    private static long Publish(SqliteConnection db, SqliteTransaction? transaction, Cargo car, DateTimeOffset now)
    {
        using var cmd = db.CreateCommand();
        cmd.Transaction = transaction;
        // Finish the write before opening a reader. last_insert_rowid()
        // belongs to this connection, even if another writer commits first.
        cmd.CommandText = """
            INSERT INTO cars (published, cargo, studs) VALUES ($time, $cargo, $studs);
            SELECT last_insert_rowid();
            """;
        cmd.Parameters.AddWithValue("$time", now.ToUnixTimeSeconds());
        cmd.Parameters.AddWithValue("$cargo", JsonSerializer.Serialize(car, JsonSerializerOptions.Web));
        cmd.Parameters.AddWithValue("$studs", car.Pieces.Sum(piece => piece[2]));
        return (long)cmd.ExecuteScalar()!;
    }

    public bool Remove(long number) => Write(cmd => RemoveCar(cmd, number, "removed"));

    public Totals Stats(DateTimeOffset now)
    {
        using var db = Open();
        using var cmd = db.CreateCommand();
        cmd.CommandText = """
            SELECT count(*), coalesce(sum(studs),0),
                   count(*) FILTER (WHERE published > $since AND published <= $now)
            FROM cars
            """;
        cmd.Parameters.AddWithValue("$since", now.AddDays(-1).ToUnixTimeSeconds());
        cmd.Parameters.AddWithValue("$now", now.ToUnixTimeSeconds());
        using var reader = cmd.ExecuteReader();
        reader.Read();
        return new Totals(reader.GetInt64(0), reader.GetInt64(1), reader.GetInt64(2));
    }

    public List<Car> Browse(long? before, long? after, long? around, int limit)
    {
        using var db = Open();
        using var cmd = db.CreateCommand();
        // Each query is one SQLite snapshot. Seek by number so appending
        // another car never shifts a page someone is already reading.
        if (around.HasValue)
        {
            cmd.CommandText = """
                WITH older AS (SELECT * FROM cars WHERE number < $id ORDER BY number DESC LIMIT $radius),
                     newer AS (SELECT * FROM cars WHERE number > $id ORDER BY number LIMIT $radius)
                SELECT number, published, cargo FROM older
                UNION ALL SELECT number, published, cargo FROM cars WHERE number = $id
                UNION ALL SELECT number, published, cargo FROM newer ORDER BY number
                """;
            cmd.Parameters.AddWithValue("$id", around.Value);
            cmd.Parameters.AddWithValue("$radius", (limit - 1) / 2);
        }
        else
        {
            cmd.CommandText = after.HasValue
                ? "SELECT number, published, cargo FROM cars WHERE number > $id ORDER BY number LIMIT $limit"
                : "SELECT number, published, cargo FROM cars WHERE number < $id ORDER BY number DESC LIMIT $limit";
            cmd.Parameters.AddWithValue("$id", after ?? before ?? long.MaxValue);
            cmd.Parameters.AddWithValue("$limit", limit);
        }
        using var reader = cmd.ExecuteReader();
        List<Car> cars = [];
        while (reader.Read())
            cars.Add(new Car(reader.GetInt64(0), DateTimeOffset.FromUnixTimeSeconds(reader.GetInt64(1)),
                             JsonSerializer.Deserialize<JsonElement>(reader.GetString(2))));
        if (!after.HasValue && !around.HasValue)
            cars.Reverse();
        return cars;
    }
}
