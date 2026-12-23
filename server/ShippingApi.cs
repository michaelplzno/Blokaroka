using System.Net;
using System.Text.Json;
using Microsoft.Extensions.Caching.Memory;

namespace TaskbarExpress;

public static class ShippingApi
{
    public static void Map(WebApplication app, TrainStore store)
    {
        var limits = new RequestLimits();
        app.Lifetime.ApplicationStopped.Register(limits.Dispose);
        string Source(HttpRequest request) => RequestLimits.Source(app, request);

        var api = app.MapGroup("/api");
        api.AddEndpointFilter(async (context, next) =>
        {
            var request = context.HttpContext.Request;
            // Non-simple requests only. A form or foreign page cannot
            // silently submit a creation or file reports for the visitor.
            if (request.Headers["X-Blokaroka"] != "1" ||
                (request.Headers.TryGetValue("Sec-Fetch-Site", out var site) && site != "same-origin"))
                return Results.StatusCode(403);
            if (request.ContentLength is > 8192 || request.Headers.ContainsKey("Transfer-Encoding"))
                return Results.StatusCode(413);
            if (!limits.Take("requests:" + Source(request), 120, TimeSpan.FromMinutes(1)))
                return Results.StatusCode(429);
            return await next(context);
        });

        api.MapPost("/shipments", async (HttpRequest request) =>
        {
            var ticket = Ticket(request);
            if (ticket is null || !request.HasJsonContentType() || request.ContentLength is not (>= 1 and <= 8192))
                return Results.BadRequest();
            var bytes = new byte[(int)request.ContentLength.Value];
            Cargo cargo;
            try
            {
                await request.Body.ReadExactlyAsync(bytes, request.HttpContext.RequestAborted);
                cargo = Cargo.Parse(bytes);
            }
            catch (Exception ex) when (ex is InvalidDataException or JsonException or EndOfStreamException)
            {
                return Results.BadRequest();
            }

            var shipment = store.Submit(ticket, cargo, () =>
                limits.Take("drops:" + Source(request), 6, TimeSpan.FromMinutes(10)));
            return shipment.State switch
            {
                "conflict" => Results.Conflict(),
                "limited" => Results.StatusCode(429),
                _ => Results.Ok(new { receipt = ticket, shipment.State, shipment.Number, shipment.Link })
            };
        });

        api.MapPost("/shipments/status", (HttpRequest request) =>
            Ticket(request) is string ticket && store.Status(ticket) is Shipment item
                ? Results.Ok(item) : Results.NotFound());
        api.MapPost("/shipments/withdraw", (HttpRequest request) =>
            Ticket(request) is string ticket && store.Withdraw(ticket) is Shipment item
                ? Results.Ok(item) : Results.NotFound());
        api.MapPost("/train/{number:long}/report", (HttpRequest request, long number, string reason) =>
        {
            if (reason is not ("inappropriate" or "harassment" or "spam" or "other") || number < 1)
                return Results.BadRequest();
            if (!limits.Take("reports:" + Source(request), 10, TimeSpan.FromMinutes(10)))
                return Results.StatusCode(429);
            return store.Report(number, reason) ? Results.Ok() : Results.NotFound();
        });
    }

    private static string? Ticket(HttpRequest request)
    {
        var key = request.Headers["X-Train-Ticket"].ToString();
        return key.Length == 64 && key.All(char.IsAsciiHexDigitLower) ? key : null;
    }
}

internal sealed class RequestLimits : IDisposable
{
    // Nginx overwrites X-Real-IP. Trust it only on this host's loopback
    // listener. Keep addresses in bounded, temporary counters only.
    internal static string Source(WebApplication app, HttpRequest request)
    {
        var peer = request.HttpContext.Connection.RemoteIpAddress;
        if (!app.Environment.IsDevelopment() && peer is not null && IPAddress.IsLoopback(peer) &&
            IPAddress.TryParse(request.Headers["X-Real-IP"], out var source))
            peer = source;
        return peer?.ToString() ?? "local";
    }

    private readonly MemoryCache counters = new(new MemoryCacheOptions { SizeLimit = 20000 });
    private sealed class Counter { public int Used; }

    public bool Take(string key, int max, TimeSpan window)
    {
        lock (counters)
        {
            if (!counters.TryGetValue(key, out Counter? counter))
            {
                if (counters.Count >= 20000)
                    return false;
                counter = new Counter();
                counters.Set(key, counter, new MemoryCacheEntryOptions()
                    .SetSize(1).SetAbsoluteExpiration(window));
            }
            return ++counter!.Used <= max;
        }
    }
    public void Dispose() => counters.Dispose();
}

public sealed class PendingExpiry(TrainStore store) : BackgroundService
{
    protected override async Task ExecuteAsync(CancellationToken stop)
    {
        using var timer = new PeriodicTimer(TimeSpan.FromHours(1));
        do { store.ExpirePending(DateTimeOffset.UtcNow); }
        while (await timer.WaitForNextTickAsync(stop));
    }
}
