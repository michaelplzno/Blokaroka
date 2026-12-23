using Microsoft.Data.Sqlite;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace TaskbarExpress;

public record Shipment(string State, long? Number)
{
    public string? Link => Number is long n ? $"/train/{n}" : null;
}

public record ReviewItem(long Number, string Reason, Cargo Cargo, DateTimeOffset Received);

public sealed partial class TrainStore
{
    // An immediate transaction serializes competing writers before they read
    // the queue. Approval, withdrawal and retries cannot race to publish twice.
    private T Write<T>(Func<SqliteCommand, T> operation)
    {
        using var db = Open();
        using var transaction = db.BeginTransaction(deferred: false);
        using var cmd = db.CreateCommand();
        cmd.Transaction = transaction;
        var result = operation(cmd);
        transaction.Commit();
        return result;
    }

    private static string Digest(string value) =>
        Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(value)));

    private static Shipment? Lookup(SqliteCommand cmd)
    {
        cmd.CommandText = "SELECT state, car FROM shipments WHERE ticket = $ticket";
        using var row = cmd.ExecuteReader();
        return row.Read() ? new Shipment(row.GetString(0), row.IsDBNull(1) ? null : row.GetInt64(1)) : null;
    }

    public Shipment? Status(string ticket)
    {
        using var db = Open();
        using var cmd = db.CreateCommand();
        cmd.Parameters.AddWithValue("$ticket", Digest(ticket));
        return Lookup(cmd);
    }

    // The client saves a random ticket before the first POST. It doubles as
    // the retry key, even when the first response never reaches the player.
    public Shipment Submit(string ticket, Cargo build, Func<bool> allowNew) => Write(cmd =>
    {
        string json = JsonSerializer.Serialize(build, JsonSerializerOptions.Web);
        var fingerprint = Digest(json);
        cmd.Parameters.AddWithValue("$ticket", Digest(ticket));
        cmd.CommandText = "SELECT fingerprint FROM shipments WHERE ticket = $ticket";
        if (cmd.ExecuteScalar() is string existing)
            return existing == fingerprint ? Lookup(cmd)! : new Shipment("conflict", null);

        cmd.CommandText = "SELECT count(*) FROM shipments WHERE state = 'pending'";
        if ((long)cmd.ExecuteScalar()! >= 1000 || !allowNew())
            return new Shipment("limited", null);

        cmd.Parameters.AddWithValue("$fingerprint", fingerprint);
        cmd.Parameters.AddWithValue("$json", json);
        cmd.CommandText = """
            INSERT INTO shipments(ticket,fingerprint,submitted,state,cargo)
            VALUES($ticket,$fingerprint,unixepoch(),'pending',$json)
            """;
        cmd.ExecuteNonQuery();
        return new Shipment("pending", null);
    });

    public Shipment? Withdraw(string ticket) => Write(cmd =>
    {
        cmd.Parameters.AddWithValue("$ticket", Digest(ticket));
        var current = Lookup(cmd);
        if (current?.Number is long n)
            RemoveCar(cmd, n, "withdrawn");
        else if (current?.State == "pending")
        {
            cmd.CommandText = "UPDATE shipments SET state='withdrawn',cargo=NULL WHERE ticket=$ticket";
            cmd.ExecuteNonQuery();
        }
        return Lookup(cmd);
    });

    // Keep only one open report per car and reason. A report cannot take a
    // creation down on its own, even when many people click the same reason.
    public bool Report(long car, string reason) => Write(cmd =>
    {
        cmd.Parameters.AddWithValue("$car", car);
        cmd.Parameters.AddWithValue("$reason", reason);
        cmd.CommandText = """
            INSERT INTO reports(car,reason,reported)
            SELECT number,$reason,unixepoch() FROM cars WHERE number=$car
            ON CONFLICT(car,reason) DO UPDATE SET reported=excluded.reported
            """;
        return cmd.ExecuteNonQuery() == 1;
    });

    public bool DismissReports(long car) => Write(cmd =>
    {
        cmd.Parameters.AddWithValue("$car", car);
        cmd.CommandText = "DELETE FROM reports WHERE car=$car";
        return cmd.ExecuteNonQuery() > 0;
    });

    private static bool RemoveCar(SqliteCommand cmd, long number, string state)
    {
        cmd.Parameters.AddWithValue("$car", number);
        cmd.Parameters.AddWithValue("$state", state);
        cmd.CommandText = """
            DELETE FROM reports WHERE car=$car;
            UPDATE shipments SET state=$state, car=NULL WHERE car=$car;
            DELETE FROM cars WHERE number=$car;
            SELECT changes();
            """;
        return (long)cmd.ExecuteScalar()! == 1;
    }

    // The console can print the whole queue. Browser reviewers see a few
    // previews at a time. Neither view needs a builder's private ticket.
    public List<ReviewItem> Queue(bool reports, int limit = -1, int skip = 0)
    {
        using var db = Open();
        using var cmd = db.CreateCommand();
        cmd.CommandText = reports
            ? """
              SELECT car, group_concat(reason, ', '), cargo, min(reported) FROM reports
              JOIN cars ON cars.number=reports.car GROUP BY car ORDER BY min(reported), car
              LIMIT $limit OFFSET $skip
              """
            : """
              SELECT id, 'pending', cargo, submitted FROM shipments WHERE state='pending'
              ORDER BY id LIMIT $limit OFFSET $skip
              """;
        cmd.Parameters.AddWithValue("$limit", limit);
        cmd.Parameters.AddWithValue("$skip", skip);
        using var rows = cmd.ExecuteReader();
        List<ReviewItem> result = [];
        while (rows.Read())
            result.Add(new(rows.GetInt64(0), rows.GetString(1),
                Cargo.Parse(Encoding.UTF8.GetBytes(rows.GetString(2))),
                DateTimeOffset.FromUnixTimeSeconds(rows.GetInt64(3))));
        return result;
    }

    public Shipment? Decide(long id, bool approve) => Write<Shipment?>(cmd =>
    {
        cmd.Parameters.AddWithValue("$id", id);
        // A reviewer can have a tab open across the expiry boundary.
        cmd.CommandText = """
            SELECT cargo FROM shipments WHERE id=$id AND state='pending'
            AND submitted > unixepoch('now', '-14 days')
            """;
        if (cmd.ExecuteScalar() is not string json)
            return null;

        long? number = approve ? Publish(cmd.Connection!, cmd.Transaction,
            Cargo.Parse(Encoding.UTF8.GetBytes(json)), DateTimeOffset.UtcNow) : null;
        string state = approve ? "approved" : "declined";
        cmd.Parameters.AddWithValue("$state", state);
        cmd.Parameters.AddWithValue("$number", (object?)number ?? DBNull.Value);
        cmd.CommandText = "UPDATE shipments SET state=$state, car=$number, cargo=NULL WHERE id=$id";
        cmd.ExecuteNonQuery();
        return new Shipment(state, number);
    });

    // A closed ticket keeps a fingerprint to prevent stale retries. The
    // private queue never needs to keep a build once it has left review.
    public void ExpirePending(DateTimeOffset now)
    {
        using var db = Open();
        using var cmd = db.CreateCommand();
        cmd.Parameters.AddWithValue("$cutoff", now.AddDays(-14).ToUnixTimeSeconds());
        cmd.CommandText = "UPDATE shipments SET state='expired', cargo=NULL WHERE state='pending' AND submitted <= $cutoff";
        cmd.ExecuteNonQuery();
    }
}
