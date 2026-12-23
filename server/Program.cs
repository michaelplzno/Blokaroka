using TaskbarExpress;

var builder = WebApplication.CreateBuilder(args);
var local = builder.Environment.IsDevelopment();
var path = builder.Configuration["TrainDb"] ??
    (local ? "train.local.sqlite" : throw new InvalidOperationException("Set TrainDb to a persistent SQLite file."));
var store = new TrainStore(path);

// Command-line imports and desktop drops are local preview features.
if (builder.Configuration["ImportCar"] is string file)
{
    if (!local)
        throw new InvalidOperationException("ImportCar is for Development only.");
    var car = Cargo.Parse(File.ReadAllBytes(file));
    var number = store.Publish(car, DateTimeOffset.UtcNow);
    Console.WriteLine($"Added local car #{number}");
    return;
}

var app = builder.Build();
app.UseDefaultFiles();
app.UseStaticFiles();
app.MapGet("/train/{number:long}", (IWebHostEnvironment env) =>
    Results.File(Path.Combine(env.WebRootPath, "index.html"), "text/html"));
TrainApi.Map(app, store);
if (local)
    TrainApi.MapLocalDock(app, store);
app.Run();

public static class TrainApi
{
    // Never expose a public posting route. Only a native client on this
    // machine can drop a build on the development train. Reject browser
    // requests, including those from other origins and forwarded hosts.
    public static void MapLocalDock(WebApplication app, TrainStore store)
    {
        app.MapPost("/local/dock", async (HttpRequest request) =>
        {
            var peer = request.HttpContext.Connection.RemoteIpAddress;
            if (peer is null || !System.Net.IPAddress.IsLoopback(peer) ||
                request.Host.Host != "127.0.0.1" || request.Headers.ContainsKey("Origin") ||
                request.Headers.ContainsKey("Sec-Fetch-Site") ||
                request.Headers["X-Blokaroka-Dock"] != "1")
                return Results.StatusCode(403);
            if (!request.HasJsonContentType() || request.ContentLength is not (>= 1 and <= 8192))
                return Results.BadRequest();

            var data = new byte[(int)request.ContentLength.Value];
            await request.Body.ReadExactlyAsync(data, request.HttpContext.RequestAborted);
            try
            {
                var cargo = Cargo.Parse(data);
                var publishedAt = DateTimeOffset.UtcNow;
                var number = store.Publish(cargo, publishedAt);
                return Results.Ok(new[] { new { number, publishedAt, cargo } });
            }
            catch (Exception error) when (error is InvalidDataException or System.Text.Json.JsonException)
            {
                return Results.BadRequest();
            }
        });
    }

    public static void Map(WebApplication app, TrainStore store)
    {
        app.MapGet("/api/stats", () => store.Stats(DateTimeOffset.UtcNow));
        app.MapGet("/api/train", (long? before, long? after, long? around, int limit = 9) =>
        {
            // A centered page has equal room on each side of the selected car.
            // The train ends can yield a shorter page.
            if (limit is < 1 or > 31 || before is <= 0 || after is <= 0 || around is <= 0 ||
                (before.HasValue && after.HasValue) ||
                (around.HasValue && (before.HasValue || after.HasValue || limit % 2 == 0)))
                return Results.BadRequest();
            var cars = store.Browse(before, after, around, limit);
            if (around.HasValue && !cars.Any(car => car.Number == around))
                return Results.NotFound();
            return Results.Ok(cars);
        });
    }
}
