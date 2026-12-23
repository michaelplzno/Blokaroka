using TaskbarExpress;
using Microsoft.AspNetCore.Connections.Features;
using System.Net.Sockets;

var builder = WebApplication.CreateBuilder(args);
var local = builder.Environment.IsDevelopment();
var staging = builder.Environment.IsStaging();
var production = builder.Environment.IsProduction();
if (staging || production)
    builder.Logging.AddFilter("Microsoft.AspNetCore.Hosting.Diagnostics", LogLevel.Warning);
var path = builder.Configuration["TrainDb"] ??
    (local ? "train.local.sqlite" : throw new InvalidOperationException("Set TrainDb to a persistent SQLite file."));
var store = new TrainStore(path);
if (builder.Configuration["Review"] is string action)
{
    Environment.ExitCode = Review.Run(store, action, builder.Configuration["Number"]);
    return;
}

// Only a configured deployment exposes review and submission routes.
// The Unix socket issues reviewer codes. Nginx only reaches loopback.
var dock = staging || production ? builder.Configuration["OperatorSocket"] : null;
if (!string.IsNullOrEmpty(dock))
{
    builder.WebHost.ConfigureKestrel(options =>
    {
        options.Listen(System.Net.IPAddress.Loopback, production ? 5275 : 5274);
        options.ListenUnixSocket(dock);
    });
}

// Staging imports are limited to the operator running the CLI.
if (builder.Configuration["ImportCar"] is string file)
{
    if (!local && !staging)
        throw new InvalidOperationException("ImportCar is for Development or Staging only.");
    var car = Cargo.Parse(File.ReadAllBytes(file));
    var number = store.Publish(car, DateTimeOffset.UtcNow);
    Console.WriteLine($"Added local car #{number}");
    return;
}

builder.Services.AddSingleton(store);
builder.Services.AddHostedService<PendingExpiry>();
var app = builder.Build();
app.Use(async (context, next) =>
{
    context.Response.Headers.CacheControl = "no-store";
    await next();
});
app.Use(async (context, next) =>
{
    if (context.Request.Path.Equals("/index.html"))
        context.Response.Redirect("/", true);
    else
        await next();
});
app.UseStaticFiles();
Hub.Map(app, store);
TrainApi.Map(app, store);
if (local || staging || !string.IsNullOrEmpty(dock))
    ShippingApi.Map(app, store);
if (!string.IsNullOrEmpty(dock))
    AdminApi.Map(app, store, new ReviewSessions(), production ? Hub.Public : Hub.Staging);
if (local)
    TrainApi.MapLocalDock(app, store);
else if (staging && !string.IsNullOrEmpty(dock))
    TrainApi.MapLocalDock(app, store, requireSocket: true);
app.Run();

public static class TrainApi
{
    public static void MapLocalDock(WebApplication app, TrainStore store, bool requireSocket = false)
    {
        app.MapPost("/local/dock", async (HttpRequest request) =>
        {
            var peer = request.HttpContext.Connection.RemoteIpAddress;
            // Check the actual transport. No forwarded headers or client
            // claim can turn a request from the reverse proxy into a drop.
            var transport = request.HttpContext.Features.Get<IConnectionSocketFeature>();
            var trusted = requireSocket
                ? transport?.Socket.AddressFamily == AddressFamily.Unix
                : peer is not null && System.Net.IPAddress.IsLoopback(peer);
            if (!trusted || request.Host.Host != "127.0.0.1" || request.Headers.ContainsKey("Origin") ||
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
